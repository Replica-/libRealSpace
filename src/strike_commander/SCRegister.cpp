//
//  SCRegister.cpp
//  libRealSpace
//
//  Created by fabien sanglard on 1/31/2014.
//  Copyright (c) 2014 Fabien Sanglard. All rights reserved.
//

#include "precomp.h"
SCRegister::SCRegister() {
    if (Game == nullptr) {
        Game = &GameEngine::instance();
    }
    m_keyboard = Game->getKeyboard();

    // Actions nécessaires (à ajouter dans enum InputAction)
    m_keyboard->registerAction(InputAction::KEY_TAB);
    m_keyboard->registerAction(InputAction::KEY_RETURN);
    m_keyboard->bindKeyToAction(InputAction::KEY_TAB, SDL_SCANCODE_TAB);
    m_keyboard->bindKeyToAction(InputAction::KEY_RETURN, SDL_SCANCODE_RETURN);
    m_keyboard->bindMouseButtonToAction(InputAction::MOUSE_LEFT, SDL_BUTTON_LEFT);
    // Création des éditeurs
    m_editorFirstName = m_keyboard->createTextEditor();
    m_editorName      = m_keyboard->createTextEditor();
    m_editorCallsign  = m_keyboard->createTextEditor();
}

SCRegister::~SCRegister() {
    m_keyboard = nullptr;
    InputActionSystem::getInstance().setSpecialKeyCallback(m_prevSpecialKeyCB);
    m_keyboard = nullptr;
}

void SCRegister::init() {
    TreEntry* entryMountain = Assets.GetEntryByName(Assets.optshps_filename);
    PakArchive pak;
    pak.InitFromRAM("",entryMountain->data,entryMountain->size);

    PakArchive bookPak;
    bookPak.InitFromRAM("subPak board",
                        pak.GetEntry(OptionShapeID::START_GAME_REGISTRATION)->data ,
                        pak.GetEntry(OptionShapeID::START_GAME_REGISTRATION)->size);
    book.init(bookPak.GetEntry(0)->data, bookPak.GetEntry(0)->size);

    VGAPalette* rendererPalette = VGA.getPalette();
    this->palette = *rendererPalette;

    TreEntry* palettesEntry = Assets.GetEntryByName(Assets.optpals_filename);
    PakArchive palettesPak;
    palettesPak.InitFromRAM("OPTSHPS.PAK",palettesEntry->data,palettesEntry->size);

    ByteStream paletteReader;
    paletteReader.Set(palettesPak.GetEntry(OPTPALS_PAK_STARTGAME_REGISTRATION)->data, palettesPak.GetEntry(OPTPALS_PAK_STARTGAME_REGISTRATION)->size);
    this->palette.ReadPatch(&paletteReader);

    // The original writes the names as typed with the licence form's font (FORMFONT.SHP) in dark blue ink,
    // RGB (20, 36, 60) on its screen (doc/decomp/FRONTEND.md).
    this->font = FontManager.GetFont("..\\..\\DATA\\FONTS\\FORMFONT.SHP");
    {
        uint8_t glyph = 0;
        RLEShape *a = this->font != nullptr ? this->font->GetShapeForChar('a') : nullptr;
        if (a != nullptr) {
            FrameBuffer probe(320, 200);
            probe.fillWithColor(0);
            Point2D at = {10, 10};
            RLEShape copy = *a;
            copy.SetPosition(&at);
            probe.drawShape(&copy);
            for (size_t i = 0; i < 320 * 200 && glyph == 0; i++) {
                glyph = probe.framebuffer[i];
            }
        }
        int best = 0;
        int bestDist = 1 << 30;
        for (int i = 0; i < 256; i++) {
            int dr = (int)this->palette.colors[i].r - 20;
            int dg = (int)this->palette.colors[i].g - 36;
            int db = (int)this->palette.colors[i].b - 60;
            int dist = dr * dr + dg * dg + db * db;
            if (dist < bestDist) {
                bestDist = dist;
                best = i;
            }
        }
        this->ink = (uint8_t)(best - glyph);
        printf("REGISTER: font colour %d, ink %d (offset %d)\n", glyph, best, this->ink);
    }

    m_zoneName = new SCZone();
    m_zoneName->id = 0;
    m_zoneName->position = {87,99};
    m_zoneName->dimension = {60,6};
    m_zoneName->active = true;
    m_zoneName->onclick = [this](void*, int){ activateEditor(0); };
    zones.push_back(m_zoneName);

    m_zoneFirstName = new SCZone();
    m_zoneFirstName->id = 1;
    m_zoneFirstName->position = {171,99};
    m_zoneFirstName->dimension = {60,6};
    m_zoneFirstName->active = true;
    m_zoneFirstName->onclick = [this](void*, int){ activateEditor(1); };
    zones.push_back(m_zoneFirstName);

    m_zoneCallsign = new SCZone();
    m_zoneCallsign->id = 2;
    m_zoneCallsign->position = {120,105};
    m_zoneCallsign->dimension = {60,6};
    m_zoneCallsign->active = true;
    m_zoneCallsign->onclick = [this](void*, int){ activateEditor(2); };
    zones.push_back(m_zoneCallsign);

    // a new game starts with the names set in config.ini ([Gameplay] player_firstname / player_lastname), if any;
    // they stay editable here
    Config &config = Config::getInstance();
    std::string first = config.getString("Gameplay", "player_firstname", "");
    std::string last = config.getString("Gameplay", "player_lastname", "");
    if (!first.empty()) {
        GameState.player_firstname = first;
    }
    if (!last.empty()) {
        GameState.player_name = last;
    }
    // placeholder names so a new game goes straight to the callsign; click a name field to change it
    if (GameState.player_firstname.empty()) {
        GameState.player_firstname = SCState::DEFAULT_FIRSTNAME;
    }
    if (GameState.player_name.empty()) {
        GameState.player_name = SCState::DEFAULT_LASTNAME;
    }
    m_editorFirstName->setText(GameState.player_firstname);
    m_editorName->setText(GameState.player_name);
    m_editorCallsign->setText(GameState.player_callsign);

    activateEditor(2);

    // The original (OPTTEST, logged with the debugger) plays the licence its own tune, not the game flow's: the
    // sequencer gets no request until Enter, then tune 0 starts from its beginning as the airfield appears. The licence
    // tune is GAMEFLOW set 1's third track (track 9 of the set the new game selects; matched on the recording).
    // Starting the game flow's tune 0 here instead ran it into its long silent passage by the time of the airfield.
    // The game flow (initialised just before) has already asked for its tune: keep it for Enter.
    Mixer.switchBank(1);
    m_flowTune = Mixer.getRequestedMusicID();
    Mixer.stopMusic();
    Mixer.playMusic(LICENCE_TUNE);
}

void SCRegister::activateEditor(int index) {
    if (index < 0 || index > 2) return;

    commitActiveEditor();

    m_activeEditor = index;

    m_editorFirstName->setActive(false);
    m_editorName->setActive(false);
    m_editorCallsign->setActive(false);

    SDL_Rect r;
    switch (m_activeEditor) {
        case 1: // Firstname
            r = { m_zoneFirstName->position.x, m_zoneFirstName->position.y,
                  m_zoneFirstName->dimension.x, m_zoneFirstName->dimension.y };
            m_editorFirstName->setText(GameState.player_firstname);
            m_editorFirstName->setActive(true, &r);
            break;
        case 0: // Name
            r = { m_zoneName->position.x, m_zoneName->position.y,
                  m_zoneName->dimension.x, m_zoneName->dimension.y };
            m_editorName->setText(GameState.player_name);
            m_editorName->setActive(true, &r);
            break;
        case 2: // Callsign
            r = { m_zoneCallsign->position.x, m_zoneCallsign->position.y,
                  m_zoneCallsign->dimension.x, m_zoneCallsign->dimension.y };
            m_editorCallsign->setText(GameState.player_callsign);
            m_editorCallsign->setActive(true, &r);
            break;
    }
}

void SCRegister::commitActiveEditor() {
    switch (m_activeEditor) {
        case 1:
            GameState.player_firstname = m_editorFirstName->getText();
            break;
        case 0:
            GameState.player_name = m_editorName->getText();
            break;
        case 2:
            GameState.player_callsign = m_editorCallsign->getText();
            break;
    }
}

void SCRegister::checkKeyboard(void) {
    checkZones();
    if (!m_keyboard) return;
    if (m_tabSuppressFrames > 0) m_tabSuppressFrames--;
    
    commitActiveEditor();

    if (m_tabSuppressFrames == 0 && m_keyboard->isActionJustPressed(InputAction::KEY_TAB)) {
        int next = (m_activeEditor + 1) % 3;
        activateEditor(next);
        m_tabSuppressFrames = 1;
    }

    if (m_keyboard->isActionJustPressed(InputAction::KEY_RETURN)) {
        if (!GameState.player_callsign.empty() &&
            !GameState.player_firstname.empty() &&
            !GameState.player_name.empty()) {

            for (int i=0; i<256; i++)
                GameState.requierd_flags[i] = false;

            m_editorFirstName->setActive(false);
            m_editorName->setActive(false);
            m_editorCallsign->setActive(false);

            // the licence tune stops and the game flow's tune starts from the top right away (the original: 0.8 s
            // after Enter), not when the airfield scene first draws
            Mixer.stopMusic();
            if (m_flowTune != UINT32_MAX) {
                Mixer.switchBank(1);
                Mixer.playMusic(m_flowTune);
            }
            stop();
        } else {
            // the original fills the fields in order: surname (0), first name (1), callsign (2)
            if (GameState.player_name.empty())
                activateEditor(0);
            else if (GameState.player_firstname.empty())
                activateEditor(1);
            else if (GameState.player_callsign.empty())
                activateEditor(2);
            else
                activateEditor( (m_activeEditor+1)%3 );
        }
    }
}
void SCRegister::checkZones() {
    for (auto zone : zones) {
        if (zone->active) {
            if (Mouse.getPosition().x > zone->position.x &&
                Mouse.getPosition().x < zone->position.x + zone->dimension.x &&
                Mouse.getPosition().y > zone->position.y &&
                Mouse.getPosition().y < zone->position.y + zone->dimension.y) {
                // HIT !
                Mouse.setMode(SCMouse::VISOR);

                if (Mouse.buttons[MouseButton::LEFT].event == MouseButton::PRESSED) {
                    Mouse.buttons[MouseButton::LEFT].event = MouseButton::NONE;
                    zone->onclick(nullptr, zone->id);

                }
                return;
            }
        }
    }

    Mouse.setMode(SCMouse::CURSOR);
}
void SCRegister::runFrame(void) {
    checkButtons();
    checkKeyboard();

    VGA.activate();
    FrameBuffer *fb = VGA.getFrameBuffer();
    fb->clear();
    VGA.setPalette(&this->palette);

    
    fb->drawShape(&book);

    std::string firstNameDisplay = (m_activeEditor==1) ? m_editorFirstName->getDisplayText()
                                                       : GameState.player_firstname;
    std::string nameDisplay      = (m_activeEditor==0) ? m_editorName->getDisplayText()
                                                       : GameState.player_name;
    std::string callsignDisplay  = (m_activeEditor==2) ? m_editorCallsign->getDisplayText()
                                                       : GameState.player_callsign;

    // positions matched to the original's screen (first ink pixel of "smith" at (91, 97), "john" (176, 97),
    // "ace" (124, 106))
    fb->printText(this->font, {174,97}, firstNameDisplay, this->ink);
    fb->printText(this->font, {91,97},  nameDisplay, this->ink);
    fb->printText(this->font, {124,103}, callsignDisplay, this->ink);

    Mouse.draw();

    VGA.vSync();
}