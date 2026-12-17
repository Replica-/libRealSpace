//
//  SCCockpit.cpp
//  libRealSpace
//
//  Created by Rémi LEONARD on 02/09/2024.
//  Copyright (c) 2014 Fabien Sanglard. All rights reserved.
//
#include "precomp.h"
#include "SCCockpit.h"
#include <sstream>
#include <iomanip>
#include <algorithm>
#include <climits>
#include "../engine/gametimer.h"
#include "../realspace/RSAirdens.h"
#include "../realspace/RSSmokeSet.h"

// sub_8D2C9: the background colour of every MFD screen object (byte +45h, set to D9h)
static const uint8_t MFD_SCREEN_COLOUR = 0xD9;


static bool projectRealToHUD( Vector3D targetWorld,  Matrix planeFromWorld,  Vector3D eyeLocal,
                              FrameBuffer *fb, int &outX, int &outY) {
    // Transform target into plane local frame (-Z = forward, X = right, Y = up)
    Vector3D targetLocal = targetWorld.transformPoint(planeFromWorld);

    // Direction from eye to target
    Vector3D dir = {
        targetLocal.x - eyeLocal.x,
        targetLocal.y - eyeLocal.y,
        targetLocal.z - eyeLocal.z
    };

    // -Z = devant : dir.z doit être négatif pour que la cible soit devant
    const float forward = -dir.z;
    if (forward <= 0.001f)
        return false;

    // Géométrie du quad HUD dans le repère local (-Z=avant)
    // Le quad est dans le plan Z = -quadDist
    const float quadDist = (5.8f + 6.0f) * 0.5f; // 5.9 unités devant l'œil
    const float quadXmin = -1.22f, quadXmax = 1.35f; // latéral (X_local)
    const float quadYmin = -0.8f,  quadYmax = 2.0f;  // vertical (Y_local)

    // Intersection rayon avec le plan Z = -quadDist
    // eyeLocal.z + t * dir.z = -quadDist  =>  t = (-quadDist - eyeLocal.z) / dir.z
    float t = (-quadDist - eyeLocal.z) / dir.z;

    float xHit = eyeLocal.x + t * dir.x;
    float yHit = eyeLocal.y + t * dir.y;

    // Mapping UV -> pixels HUD
    float u = (xHit - quadXmin) / (quadXmax - quadXmin); // 0=gauche, 1=droite
    float v = (quadYmax - yHit) / (quadYmax - quadYmin); // 0=haut, 1=bas (Y inversé)

    outX = (int)(u * (fb->width  - 1));
    outY = (int)(v * (fb->height - 1));

    return (outX >= 0 && outX < fb->width && outY >= 0 && outY < fb->height);
}

bool SCCockpit::project_to_screen(Vector3D coord, int &Xout, int &Yout) {
    if (this->is_3d_cockpit) {
        Matrix planeFromWorld = this->player_plane->ptw.invertRigidBodyMatrixLocal();
        return projectRealToHUD(coord, planeFromWorld, {0,0,0}, this->hud_framebuffer, Xout, Yout);
    }
    Vector3D campos = this->cockpit_camera.getPosition();
    Vector3DHomogeneous v = {coord.x, coord.y, coord.z, 1.0f};

    Matrix *mproj = this->cockpit_camera.getProjectionMatrix();
    Matrix *mview = this->cockpit_camera.getViewMatrix();

    Vector3DHomogeneous mcombined = mview->multiplyMatrixVector(v);
    Vector3DHomogeneous result = mproj->multiplyMatrixVector(mcombined);
    if (result.z > 0.0f) {
        float x = result.x / result.w;
        float y = result.y / result.w;

        Xout = (int)((x + this->hud_offset_x + 1.0f) * 160.0f);
        Yout = (int)((1.0f - y - this->hud_offset_y) * 100.0f) - 1;
        return true;
    }
    return false;
}
SCCockpit::SCCockpit() {
    this->cockpit_camera.setPersective(45.0f, 320.0f / 200.0f, 0.1f, 10000.0f);
    this->subscription_id = MessageBus::getInstance().subscribeEvent(std::bind(&SCCockpit::onEvent, this, std::placeholders::_1));
}
SCCockpit::~SCCockpit() {
    if (this->subscription_id != -1) {
        MessageBus::getInstance().unsubscribe(this->subscription_id);
    }
    if (this->hud_framebuffer) {
        delete this->hud_framebuffer;
        this->hud_framebuffer = nullptr;
    }
    if (this->mfd_right_framebuffer) {
        delete this->mfd_right_framebuffer;
        this->mfd_right_framebuffer = nullptr;
    }
    if (this->mfd_left_framebuffer) {
        delete this->mfd_left_framebuffer;
        this->mfd_left_framebuffer = nullptr;
    }
}
void SCCockpit::onEvent(const EventMessage &event) {
    if (auto hit = dynamic_cast<const MissionEventActorHit *>(&event)) {
        this->onPlayerHit(*hit);
    }
}

void SCCockpit::onPlayerHit(const MissionEventActorHit &event) {
    if (this->player_plane == nullptr || event.target == nullptr) {
        return;
    }
    if (event.target->plane != this->player_plane) {
        return;
    }
    if (!this->hit_animation_playing) {
        this->cpt_x = 0;
        this->cpt_y = 0;
        this->spd_x = rand() % 2 + 1;
        this->spd_y = rand() % 2 + 1;
        this->nbframes = 20;
        this->hit_animation_playing = true;
    }
}
/**
 * SCCockpit::init
 *
 * Initialize the cockpit object from the standard SC cockpit assets.
 *
 * This function reads the palette from the standard SC palette IFF file,
 * initializes an RSPalette object from it, and assigns the result to the
 * SCCockpit::palette member variable.
 *
 * It also initializes the cockpit object from the F16 cockpit IFF file
 * and assigns the result to the SCCockpit::cockpit member variable.
 */
void SCCockpit::init() {
    RSPalette palette;
    TreEntry *entries = (TreEntry *)Assets.GetEntryByName("..\\..\\DATA\\PALETTE\\PALETTE.IFF");
    if (entries != nullptr) {
        palette.initFromFileRam(entries->data, entries->size);
    } else {
        FileData *f = Assets.GetFileData("PALETTE.IFF");
        if (f != nullptr) {
            palette.initFromFileData(f);
        }
    }
    // PALFADE.IFF FTBL / FADE (sub_98670 / sub_989B8 load it; GOG keeps it at DS:51D8): the cockpit's see-through
    // colours, as the smoke uses it (RSSmokeSet)
    if (TreEntry *fade = (TreEntry *)Assets.GetEntryByName("..\\..\\DATA\\PALETTE\\PALFADE.IFF")) {
        this->fade_tables = loadFadeTables(fade->data, fade->size);
    }
    PakArchive *pak_crash{nullptr};
    TreEntry *crashed_animation_entry = (TreEntry *)Assets.GetEntryByName("..\\..\\DATA\\OBJECTS\\EJECT.PAK");
    if (crashed_animation_entry != nullptr) {
        pak_crash = new PakArchive();
        pak_crash->InitFromRAM("EJECT", crashed_animation_entry->data, crashed_animation_entry->size);
        this->crashed_animation_frames_p1 = new RSImageSet();
        this->crashed_animation_frames_p2 = new RSImageSet();
        for (size_t i = 0; i < 5; i++) {
            ByteStream *reader = new ByteStream(pak_crash->GetEntry(i)->data, pak_crash->GetEntry(i)->size);
            uint32_t size = reader->ReadUInt32LE();
            uint8_t *data2 = (uint8_t*) malloc(size);
            memcpy(data2, pak_crash->GetEntry(i)->data, size);
            PakArchive *pak = new PakArchive();
            pak->InitFromRAM("EJECT", data2, size);
            this->crashed_animation_frames_p1->InitFromPakArchive(pak,0);
        }
        for (size_t i = 5; i < 8; i++) {
            ByteStream *reader = new ByteStream(pak_crash->GetEntry(i)->data, pak_crash->GetEntry(i)->size);
            uint32_t size = reader->ReadUInt32LE();
            uint8_t *data2 = (uint8_t*) malloc(size);
            memcpy(data2, pak_crash->GetEntry(i)->data, size);
            PakArchive *pak = new PakArchive();
            pak->InitFromRAM("EJECT", data2, size);
            this->crashed_animation_frames_p2->InitFromPakArchive(pak,0);
        }
        this->eject_animation_frames = new RSImageSet();
        this->eject_animation_frames->InitFromPakEntry(pak_crash->GetEntry(8));
    }
    this->palette = *palette.GetColorPalette();
    cockpit = nullptr;
    TreEntry *cockpit_def = nullptr;
    if (player_plane != nullptr) {
        if (player_plane->object->entity != nullptr) {
            RSEntity *e = player_plane->object->entity;
            cockpit_def = Assets.GetEntryByName("..\\..\\DATA\\OBJECTS\\" + e->cockpit_name + ".IFF");
        }
    }
    if (cockpit_def == nullptr) {
        if (player_plane->object->entity->name == "..\\..\\DATA\\OBJECTS\\F-16DES.IFF") {
            cockpit_def = Assets.GetEntryByName("..\\..\\DATA\\OBJECTS\\F16-CKPT.IFF");
            this->is_f16_cockpit = true;
        } else if (player_plane->object->entity->name == "..\\..\\DATA\\OBJECTS\\F-22.IFF") {
            cockpit_def = Assets.GetEntryByName("..\\..\\DATA\\OBJECTS\\F22-CKPT.IFF");
            this->is_f16_cockpit = false;
        } else if (player_plane->object->entity->name == "..\\..\\DATA\\OBJECTS\\F-22B.IFF") {
            cockpit_def = Assets.GetEntryByName("..\\..\\DATA\\OBJECTS\\F22-CKPT.IFF");
            this->is_f16_cockpit = false;
        }
    }
    if (cockpit_def != nullptr) {
        cockpit = new RSCockpit();
        cockpit->InitFromRam(cockpit_def->data, cockpit_def->size);
        TreEntry *hud_def = Assets.GetEntryByName("..\\..\\DATA\\OBJECTS\\HUD.IFF");
        if (hud_def != nullptr) {
            hud = new RSHud();
            hud->InitFromRam(hud_def->data, hud_def->size);
            for (int i = 0; i < 36; i++) {
                HudLine line;
                line.start.x = 0;
                line.start.y = 0 + i * 20;
                line.end.x = 70;
                line.end.y = 0 + i * 20;
                horizon.push_back(line);
            }
            hud_framebuffer = new FrameBuffer(150, 128);
            mfd_right_framebuffer = new FrameBuffer(115, 95);
            mfd_left_framebuffer = new FrameBuffer(115, 95);
            Point2D raws_size = {this->cockpit->MONI.INST.RAWS.ZOOM.GetWidth(), this->cockpit->MONI.INST.RAWS.ZOOM.GetHeight()};
            raws_framebuffer = new FrameBuffer(raws_size.x, raws_size.y);
            target_framebuffer = new FrameBuffer(320, 200);
            alti_framebuffer = new FrameBuffer(33, 29);
            speed_framebuffer = new FrameBuffer(36, 29);
            comm_framebuffer = new FrameBuffer(320, 13);
            this->font = FontManager.GetFont("..\\..\\DATA\\FONTS\\SHUDFONT.SHP");
            this->big_font = FontManager.GetFont("..\\..\\DATA\\FONTS\\HUDFONT.SHP");
        }
    }
    debug_framebuffer = new FrameBuffer(320, 200);
}
// sub_15155 (seg015:0971..09F0): the cockpit camera is the plane's position plus the eye vector of the cockpit view
// (copied to the cockpit's +167h from the CKPT INFO view entry's +11h/+15h/+19h by sub_84EC0), turned by the plane's
// matrix (sub_58828). The entries are 29 bytes after a 2-byte header, in the HPTS order (lateral, forward, up,
// 24.8); the F-16's five views all hold (0, 7.875, 1.5625), the pilot's eye 7.9 ahead of the model origin and 1.6
// above it. The gun port (HPTS 0) is 1.2 below and 1.3 left of that eye, so the gun stream runs from the lower left
// of the HUD toward the pipper.
Vector3D SCCockpit::eyeOffset(int entry) const {
    Vector3D none = {0.0f, 0.0f, 0.0f};
    if (this->cockpit == nullptr || this->player_plane == nullptr || entry < 0 || entry > 4) {
        return none;
    }
    const std::vector<uint8_t> &info = this->cockpit->infoData();
    size_t base = 2 + (size_t) entry * 29 + 0x11;
    if (info.size() < base + 12) {
        return none;
    }
    auto i32 = [&info](size_t p) {
        return (int32_t) ((uint32_t) info[p] | ((uint32_t) info[p + 1] << 8) | ((uint32_t) info[p + 2] << 16) |
                          ((uint32_t) info[p + 3] << 24));
    };
    float lateral = (float) i32(base) / 256.0f;
    float ahead = (float) i32(base + 4) / 256.0f;
    float up = (float) i32(base + 8) / 256.0f;
    const Matrix &m = this->player_plane->ptw;
    Vector3D right_axis(m.v[0][0], m.v[0][1], m.v[0][2]);
    Vector3D up_axis(m.v[1][0], m.v[1][1], m.v[1][2]);
    Vector3D nose_axis(-m.v[2][0], -m.v[2][1], -m.v[2][2]);
    return right_axis * lateral + up_axis * up + nose_axis * ahead;
}

// The view FOV of the original's files (CKPT INFO view entries, CAMR records) is the horizontal half-angle of the
// 320x200 picture: the F-16 cockpit's 40 gives a focal of 160 / tan 40 = 191 pixels, and the original's pitch
// ladder (10 degrees = 34 pixels on STRIKE.EXE's own screenshot) measures 193. The engine took the value as its
// vertical FOV (45 and 30 were hardcoded for the cockpit), so every view was zoomed in about 1.3 times.
float SCCockpit::fovyFromHalfAngle(float half_angle) {
    float t = tanf(half_angle * (float) M_PI / 180.0f) * 100.0f / 160.0f;
    return 2.0f * atanf(t) * 180.0f / (float) M_PI;
}

// CKPT INFO view entry (29 bytes after a 2-byte header): +1 word, the FOV (horizontal half-angle); +7 / +9 words, the
// projection centre on the 320x200 screen. F-16: front (160,46), left and right (160,70), rear (130,100), zoomed
// (160,62) with FOV 30. The engine centred every view at y=55 (a 0.45 offset).
void SCCockpit::viewProjection(int entry, float &fovy, float &offset_x, float &offset_y) const {
    fovy = entry == 4 ? 30.0f : 45.0f;
    offset_x = 0.0f;
    offset_y = 0.45f;
    if (this->cockpit == nullptr || entry < 0 || entry > 4) {
        return;
    }
    const std::vector<uint8_t> &info = this->cockpit->infoData();
    size_t base = 2 + (size_t) entry * 29;
    if (info.size() < base + 11) {
        return;
    }
    auto u16 = [&info](size_t p) { return (int) (int16_t) ((uint16_t) info[p] | ((uint16_t) info[p + 1] << 8)); };
    int half_angle = u16(base + 1);
    int cx = u16(base + 7);
    int cy = u16(base + 9);
    if (half_angle > 0 && half_angle < 90) {
        fovy = fovyFromHalfAngle((float) half_angle);
    }
    offset_x = (float) (cx - 160) / 160.0f;
    offset_y = (float) (100 - cy) / 100.0f;
}

void SCCockpit::RenderMFDS(Point2D mfds, FrameBuffer *fb = nullptr) {
    if (this->cockpit->MONI.SHAP.data == nullptr) {
        return;
    }
    if (!fb) {
        fb = VGA.getFrameBuffer();
    }
    this->cockpit->MONI.SHAP.SetPosition(&mfds);
    // sub_8D2C9: every MFD screen object gets the colours D9h (background, +45h -> +18h), DCh (+46h -> +17h) and
    // DFh (+47h); the screen is cleared to D9h, the dark green behind the radar and the other displays
    for (int i = 0; i < this->cockpit->MONI.SHAP.GetHeight(); i++) {
        fb->line(mfds.x, mfds.y + i, mfds.x + this->cockpit->MONI.SHAP.GetWidth(), mfds.y + i, MFD_SCREEN_COLOUR);
    }
    fb->drawShape(&this->cockpit->MONI.SHAP);
}
void SCCockpit::RenderTargetWithCam(Point2D top_left = {126, 5}, FrameBuffer *fb = nullptr) {
    if (!fb) {
        fb = VGA.getFrameBuffer();
    }
    Point2D hud_size = {68, 85};
    Point2D bottom_right = {top_left.x + hud_size.x, top_left.y + hud_size.y};

    if (this->current_target != nullptr) {
        int Xhud, Yhud;
        if (project_to_screen(this->current_target->position, Xhud, Yhud)) {

            // Check if the target is within HUD boundaries
            bool isInHud = (Xhud >= top_left.x && Xhud < bottom_right.x && Yhud >= top_left.y && Yhud < bottom_right.y);
            int hudX = Xhud - top_left.x;
            int hudY = Yhud - top_left.y;
            isInHud = (hudX >= 0 && hudX < fb->width && hudX >= 0 && hudX < fb->height);
            // If the target is within the HUD boundaries, draw a targeting indicator
            if (isInHud) {
                // Draw a targeting reticle at the position
                Point2D targetPoint = {hudX + top_left.x, hudY + top_left.y};
                RLEShape *targetShape = this->hud->small_hud->TARG->SHAPSET->GetShape(1);
                targetPoint.x = targetPoint.x - targetShape->GetWidth() / 2;
                targetPoint.y = targetPoint.y - targetShape->GetHeight() / 2;
                targetShape->SetPosition(&targetPoint);
                fb->drawShape(targetShape);
                if (this->target_in_range && this->current_weapon_id != weapon_ids::ID_20MM) {
                    RLEShape *inRangeShape = this->hud->small_hud->MISD->SHAP;
                    Point2D inRangePos = {hudX + top_left.x, hudY + top_left.y};
                    inRangePos.x = inRangePos.x - inRangeShape->GetWidth() / 2;
                    inRangePos.y = inRangePos.y - inRangeShape->GetHeight() / 2;
                    inRangeShape->SetPosition(&inRangePos);
                    fb->drawShape(inRangeShape);
                }
            }
        }
    }
}

// Fills a flat triangle in one colour, clipped to the box [bx1, bx2) x [by1, by2) (the ground radar's airfield
// overlay, sub_2FCC8 -> sub_20848 with 3 points).
static void fillTriangleClipped(FrameBuffer *fb, int x0, int y0, int x1, int y1, int x2, int y2, uint8_t colour,
                                int bx1, int bx2, int by1, int by2) {
    if (y1 < y0) { std::swap(x0, x1); std::swap(y0, y1); }
    if (y2 < y0) { std::swap(x0, x2); std::swap(y0, y2); }
    if (y2 < y1) { std::swap(x1, x2); std::swap(y1, y2); }
    if (y2 == y0) {
        return;
    }
    int ystart = std::max(y0, by1);
    int yend = std::min(y2, by2 - 1);
    for (int y = ystart; y <= yend; y++) {
        float t_long = (float) (y - y0) / (float) (y2 - y0);
        float xa = x0 + (x2 - x0) * t_long;
        float xb;
        if (y < y1) {
            xb = (y1 == y0) ? (float) x1 : x0 + (x1 - x0) * (float) (y - y0) / (float) (y1 - y0);
        } else {
            xb = (y2 == y1) ? (float) x1 : x1 + (x2 - x1) * (float) (y - y1) / (float) (y2 - y1);
        }
        int xl = (int) std::floor(std::min(xa, xb) + 0.5f);
        int xr = (int) std::floor(std::max(xa, xb) + 0.5f);
        xl = std::max(xl, bx1);
        xr = std::min(xr, bx2 - 1);
        for (int x = xl; x <= xr; x++) {
            fb->plot_pixel(x, y, colour);
        }
    }
}

static bool projectLocalAnglesToHud(const Vector3D &vLocal, FrameBuffer *fb, int &outX, int &outY) {
    // Repère avion/cockpit:
    // -Z = devant
    // +X = droite (supposé)
    // +Y = haut (supposé)
    const float forward = -vLocal.z;
    if (forward <= 0.001f)
        return false; // derrière ou trop proche du plan

    // Angles (radians)
    // az > 0 => à droite si +X est à droite
    const float az = atan2f(vLocal.x, forward);

    // el > 0 => vers le haut si +Y est vers le haut
    // (si ton Y est inversé, enlève le '-' ci-dessous)
    const float el = atan2f(vLocal.y, forward);

    // A TUNER: FOV angulaire du HUD (collimation approximée)
    const float hudFovX = 30.0f * (float)M_PI / 180.0f; // total
    const float hudFovY = 25.0f * (float)M_PI / 180.0f; // total

    const float nx = az / (hudFovX * 0.5f); // [-1..1]
    const float ny = el / (hudFovY * 0.5f); // [-1..1]

    const float cx = (fb->width - 1) * 0.5f;
    const float cy = (fb->height - 1) * 0.5f;

    outX = (int)(cx + nx * cx);
    outY = (int)(cy - ny * cy);
    return (outX >= 0 && outX < fb->width && outY >= 0 && outY < fb->height);
}

void SCCockpit::RenderTargetingReticle(FrameBuffer *fb, CHUD_SHAPE *reticleShape, Point2D hudTopLeft, Point2D hudBottomRight, Point2D hudCenter) {
    int hud_width = hudBottomRight.x - hudTopLeft.x;
    int hud_height = hudBottomRight.y - hudTopLeft.y;
    int hud_center_x = hud_width / 2;
    int hud_center_y = hud_height / 2;
    if (reticleShape == nullptr) {
        reticleShape = this->hud->small_hud->LCOS;
    }
    if (!fb) {
        fb = VGA.getFrameBuffer();
    }
    if (!this->player_plane) {
        return;
    }
    float target_distance = 0.0f;
    Vector3D avion_pos {
        this->player_plane->x,
        this->player_plane->y,
        this->player_plane->z
    };
    // loc_175BC (LCOS): the gun predict (weapon model vtable +18h, mode 0) against the locked target, normalised and
    // projected onto the HUD (x / y and z / y in the body frame, depth floored at dword_6E9A6); without a target, or
    // without a solution, the pipper sits on the boresight (the HUD centre, the nose)
    Vector3D line = this->player_plane->forward;
    float pipper_range = 1000.0f;
    if (this->current_target != nullptr) {
        Vector3D target_position = this->current_target->position;
        Vector3D target_velocity = {0.0f, 0.0f, 0.0f};
        if (this->current_target_actor != nullptr && this->current_target_actor->plane != nullptr) {
            target_velocity = this->current_target_actor->plane->worldVelocity();
        }
        target_distance = (target_position - avion_pos).Length();
        if (target_distance > 1.0f) {
            pipper_range = target_distance;
        }
        this->player_plane->gunPredict(target_position, target_velocity, line);
    }
    const Vector3D impactWorld = avion_pos + line * pipper_range;
    this->targetImpactPointWorld = impactWorld;

    

    int Xdraw = 0, Ydraw = 0;
    bool onHud = false;
    //if () {
    if (project_to_screen(impactWorld, Xdraw, Ydraw)) {
        if (this->is_3d_cockpit == false) {
            Xdraw = Xdraw - hudCenter.x + hud_center_x + hudTopLeft.x;
            Ydraw = Ydraw - hudCenter.y + hud_center_y + hudTopLeft.y;
        }
        Point2D gun_piper= {Xdraw, Ydraw};
        RLEShape *s = reticleShape->SHAPSET->GetShape(0);
        int shapeWidth = s->GetWidth();
        int shapeHeight = s->GetHeight();
        gun_piper.x -= (1+shapeWidth / 2);
        gun_piper.y -= (-1+shapeHeight / 2);
        s->SetPosition(&gun_piper);
        fb->drawShapeWithBox(s, hudTopLeft.x, hudBottomRight.x, hudTopLeft.y, hudBottomRight.y);
        int distance_to_target_index = target_distance*3.2808399f / 1000;
        if (distance_to_target_index > 12 ) {
            distance_to_target_index = 12;
        }
        std::unordered_map<int, int> distance_to_target_shape = {
            {0, 0},
            {1, 1},
            {2, 2},
            {3, 3},
            {4, 4},
            {5, 5},
            {6, 6},
            {7, 7},
            {8, 8},
            {9, 10},
            {10, 11},
            {11, 12},
            {12, 9},
            {20, 0},
            {21, 1},
            {22, 2},
            {23, 3},
            {24, 6},
            {25, 4},
            {26, 5},
            {27, 7},
            {28, 9},
            {29, 12},
            {30, 10},
            {31, 11},
            {32, 8}
        };
        
        int max_d_width = reticleShape->SHAPSET->GetShape(9)->GetWidth();
        int max_d_height = reticleShape->SHAPSET->GetShape(9)->GetHeight();
        distance_to_target_index += max_d_width == 13 ? 20 : 0;
        int offset_y = shapeHeight / 2 - ((shapeHeight - max_d_height)/2);
        if (distance_to_target_index != 0 && distance_to_target_index != 20) {
            RLEShape *distance = reticleShape->SHAPSET->GetShape(distance_to_target_shape[distance_to_target_index]);
            Point2D anchor = {Xdraw, Ydraw};
            anchor.x -= distance->leftDist+1;
            anchor.y -= offset_y-1;

            distance->SetPosition(&anchor);
            fb->drawShapeWithBox(distance, hudTopLeft.x, hudBottomRight.x, hudTopLeft.y, hudBottomRight.y);
        }
    }

    // (the engine's own "lead diamond" is gone: loc_175BC draws only the pipper and its range shape)
    if (this->current_target != nullptr) {
        int Xtarget = 0, Ytarget = 0;
        if (project_to_screen(this->current_target->position, Xtarget, Ytarget)) {
            if (this->is_3d_cockpit == false) {
                Xtarget = Xtarget - hudCenter.x + hud_center_x + hudTopLeft.x;
                Ytarget = Ytarget - hudCenter.y + hud_center_y + hudTopLeft.y;
            }
            // TARG HUD object (class 0BB0h, draw loc_1782D, air modes 0..2 with a target): sub_19BCB clips the line
            // from the HUD centre to the target's screen point against the HUD box. Inside: TARG shape 1, a plain square, on
            // the target (shape 0, a crossed square, when the target record's +50h byte is 1, a case not mapped
            // here). Clipped: shape 2, a small X, at the point where the line leaves the HUD.
            CHUD *chud = (this->face == CP_BIG) ? this->hud->large_hud : this->hud->small_hud;
            RSImageSet *targ = (chud != nullptr && chud->TARG != nullptr) ? chud->TARG->SHAPSET : nullptr;
            int cx = hudTopLeft.x + hud_center_x;
            int cy = hudTopLeft.y + hud_center_y;
            int x1 = hudTopLeft.x, y1 = hudTopLeft.y, x2 = hudBottomRight.x - 1, y2 = hudBottomRight.y - 1;
            bool inside = Xtarget >= x1 && Xtarget <= x2 && Ytarget >= y1 && Ytarget <= y2;
            size_t shape_index = 1;
            if (!inside) {
                float dx = (float) (Xtarget - cx), dy = (float) (Ytarget - cy);
                float t = 1.0f;
                if (dx > 0.0f) t = (std::min)(t, (x2 - cx) / dx);
                if (dx < 0.0f) t = (std::min)(t, (x1 - cx) / dx);
                if (dy > 0.0f) t = (std::min)(t, (y2 - cy) / dy);
                if (dy < 0.0f) t = (std::min)(t, (y1 - cy) / dy);
                Xtarget = cx + (int) (dx * t);
                Ytarget = cy + (int) (dy * t);
                shape_index = 2;
            }
            if (targ != nullptr && targ->GetNumImages() > shape_index) {
                RLEShape *mark = targ->GetShape(shape_index);
                Point2D p = {Xtarget - mark->GetWidth() / 2, Ytarget - mark->GetHeight() / 2};
                mark->SetPosition(&p);
                fb->drawShapeWithBox(mark, hudTopLeft.x, hudBottomRight.x, hudTopLeft.y, hudBottomRight.y);
            }
        }
    }

    if (debug_print) {
        Point2D debugPos = {5, 10};
        std::string debugTxt5 = "Angular speed: " + std::to_string(this->player_plane->angular_velocity.x) + ", " + std::to_string(this->player_plane->angular_velocity.y) + ", " + std::to_string(this->player_plane->angular_velocity.z);
        debug_framebuffer->printText(this->big_font, &debugPos, (char *)debugTxt5.c_str(), 0, 0, (uint32_t)debugTxt5.length(), 1, 2);

        Vector3D nose = this->player_plane->forward;
        std::string debugTxt2 = "Dist: " + std::to_string((int)target_distance) + "m lead: " +
                                std::to_string(radToDegree(acosf((std::clamp)(line.DotProduct(&nose), -1.0f, 1.0f)))) + " deg";
        debugPos.x = 5;
        debugPos.y += 8;
        debug_framebuffer->printText(this->big_font, &debugPos, (char *)debugTxt2.c_str(), 0, 0, (uint32_t)debugTxt2.length(), 1, 2);
    }
}
void SCCockpit::RenderStraffingReticle(FrameBuffer *fb, CHUD_SHAPE *reticleShape, Point2D hudTopLeft, Point2D hudBottomRight, Point2D hudCenter) {
    int hud_width = hudBottomRight.x - hudTopLeft.x;
    int hud_height = hudBottomRight.y - hudTopLeft.y;
    int hud_center_x = hud_width / 2;
    int hud_center_y = hud_height / 2;
    if (reticleShape == nullptr) {
        reticleShape = this->hud->small_hud->LCOS;
    }
    if (!fb) {
        fb = VGA.getFrameBuffer();
    }
    if (!this->player_plane) {
        return;
    }
    // loc_191A0 (STRF): the gun predict with no target, mode 1 (loc_4DC8E): the round leaves at the muzzle speed
    // (+7Ch) along the nose plus the plane's velocity, falls under gravity alone from the height above the ground
    // (plane +40h) and the pipper marks where it meets the ground: (Vx t, -h, Vz t) with
    // t = (sqrt(Vz^2 - 2 g h) + Vz) / -g, no drag
    // With a rocket pod selected the sight calls the pod's predict instead (loc_45CEA): the same fall, but the speed
    // added is the PODR DATA word (+68h) along the plane's velocity, not the TRCR muzzle speed along the nose.
    SCPlane *plane = this->player_plane;
    Vector3D velocity = plane->worldVelocity();
    SCWeaponLoadoutHardPoint *selected = nullptr;
    if (plane->selected_weapon >= 0 && plane->selected_weapon < (int) plane->weaps_load.size()) {
        selected = plane->weaps_load[plane->selected_weapon];
    }
    if (selected != nullptr && selected->objct != nullptr && selected->objct->wdat != nullptr &&
        selected->objct->wdat->weapon_id == ID_LAU3) {
        Vector3D along = velocity;
        along.Normalize();
        velocity = velocity + along * (float) selected->objct->podr_speed;
    } else {
        RSEntity *gun = nullptr;
        for (SCWeaponLoadoutHardPoint *hardpoint : plane->weaps_load) {
            if (hardpoint != nullptr && hardpoint->objct != nullptr && hardpoint->objct->wdat != nullptr &&
                hardpoint->objct->wdat->weapon_id == ID_20MM) {
                gun = hardpoint->objct;
                break;
            }
        }
        if (gun == nullptr) {
            return;
        }
        float muzzle = 1000.0f;
        if (gun->tracer_info != nullptr && gun->tracer_info->muzzle_speed > 0.0f) {
            muzzle = gun->tracer_info->muzzle_speed;
        }
        velocity = plane->forward * muzzle + velocity;
    }
    const float g = -9.8f;
    float h = plane->y - plane->groundlevel;
    float vertical = velocity.y;
    float root = vertical * vertical - 2.0f * g * h;
    if (root >= 0.0f) {
        root = -sqrtf(root);
    }
    float t = (root - vertical) / g;
    Vector3D impact_offset = {velocity.x * t, -h, velocity.z * t};
    if (impact_offset.Length() < 1e-3f) {
        return;  // the zero vector: no pipper
    }
    const Vector3D impactWorld = plane->position + impact_offset;
    this->targetImpactPointWorld = impactWorld;

    int Xdraw = 0, Ydraw = 0;
    bool onHud = false;
    if (project_to_screen(impactWorld, Xdraw, Ydraw)) {
        if (this->is_3d_cockpit == false) {
            Xdraw = Xdraw - hudCenter.x + hud_center_x + hudTopLeft.x;
            Ydraw = Ydraw - hudCenter.y + hud_center_y + hudTopLeft.y;
        }
        Point2D gun_piper= {Xdraw, Ydraw};
        RLEShape *s = reticleShape->SHAP;
        int shapeWidth = s->GetWidth();
        int shapeHeight = s->GetHeight();
        gun_piper.x -= (1+shapeWidth / 2);
        gun_piper.y -= (-1+shapeHeight / 2);
        s->SetPosition(&gun_piper);
        fb->drawShapeWithBox(s, hudTopLeft.x, hudBottomRight.x, hudTopLeft.y, hudBottomRight.y);
    }
}

void SCCockpit::RenderBombSight(FrameBuffer *fb, Point2D hudTopLeft, Point2D hudBottomRight, Point2D hudCenter) {
    int hud_width = hudBottomRight.x - hudTopLeft.x;
    int hud_height = hudBottomRight.y - hudTopLeft.y;
    int hud_center_x = hud_width / 2;
    int hud_center_y = hud_height / 2;
    // Par défaut, on dessine dans la texture HUD si elle existe
    if (!fb) {
        fb = (this->hud_framebuffer != nullptr) ? this->hud_framebuffer : VGA.getFrameBuffer();
    }
    if (!this->player_plane) {
        return;
    }

    // Zone de visée dans le HUD
    const Point2D center{fb->width / 2, fb->height / 2};
    const int width = 50;
    const int height = 60;

    const int bx1 = center.x - width / 2;
    const int bx2 = center.x + width / 2;
    const int by1 = center.y - height / 2;
    const int by2 = center.y + height / 2;

    GunSimulatedObject *weap = new GunSimulatedObject();

    
    float thrustMagnitude = 1.0f; // comme avant

    Vector3D initial_trust{0, 0, 0};
    initial_trust = this->player_plane->getWeaponIntialVector(thrustMagnitude);
    weap->obj = this->player_plane->weaps_load[this->player_plane->selected_weapon]->objct;

    weap->x = this->player_plane->x;
    weap->y = this->player_plane->y;
    weap->z = this->player_plane->z;
    weap->vx = initial_trust.x;
    weap->vy = initial_trust.y;
    weap->vz = initial_trust.z;

    weap->weight = this->player_plane->weaps_load[this->player_plane->selected_weapon]->objct->weight_in_kg;
    weap->azimuthf = this->player_plane->yaw;
    weap->elevationf = this->player_plane->pitch;
    weap->target = nullptr;
    weap->mission = this->current_mission;

    Vector3D impact{0, 0, 0};
    Vector3D velo{0, 0, 0};
    std::tie(impact, velo) = weap->ComputeTrajectoryUntilGround(this->player_plane->tps);

    Vector3D impactWorld = {impact.x, impact.y, impact.z};
    this->targetImpactPointWorld = impactWorld;
    const Matrix planeFromWorld = this->player_plane->ptw.invertRigidBodyMatrixLocal();

    const Vector2D bombAngularOffset = {0.0f, 0.0f};

    int Xhud = 0, Yhud = 0;
    if (project_to_screen(impactWorld, Xhud, Yhud)) {
        if (this->is_3d_cockpit == false) {
            Xhud = Xhud - hudCenter.x + hud_center_x + hudTopLeft.x;
            Yhud = Yhud - hudCenter.y + hud_center_y + hudTopLeft.y;
        }
        fb->plot_pixel(center.x, center.y, 223);
        fb->lineWithBox(center.x, center.y, Xhud, Yhud, 223, bx1, bx2, by1, by2);
        fb->plot_pixel(Xhud, Yhud, 223);
        fb->circle_slow(Xhud, Yhud, 6, 90);
    }

    delete weap;
}
// CCRP HUD element (update loc_185EC, draw loc_18E04; no text). The target symbol sits on the designated point, or
// before designation on the ground 3000 ahead; a steering line joins the flight-path marker to it. With a point
// designated, a fixed bar of half-length L centred half-way between the marker and the symbol, kept level with the
// horizon, and a moving release cue of the same shape whose height goes from the marker (miss >= 600) to the fixed
// bar (miss 0): the bombs go when the two meet. The engine draws the marker at the HUD centre (as its CCIP sight
// does) and the symbol as a circle (the HUD file's CCRP SHAP is not read); L is taken as 8 pixels (INFO chunk not
// read).
void SCCockpit::RenderCCRPSight(FrameBuffer *fb, Point2D hudTopLeft, Point2D hudBottomRight, Point2D hudCenter) {
    if (!fb) {
        fb = (this->hud_framebuffer != nullptr) ? this->hud_framebuffer : VGA.getFrameBuffer();
    }
    if (!this->player_plane || !this->ccrp_visible) {
        return;
    }
    int hud_center_x = (hudBottomRight.x - hudTopLeft.x) / 2;
    int hud_center_y = (hudBottomRight.y - hudTopLeft.y) / 2;
    const Point2D fpm{fb->width / 2, fb->height / 2};
    const int bx1 = fpm.x - 40;
    const int bx2 = fpm.x + 40;
    const int by1 = fpm.y - 45;
    const int by2 = fpm.y + 45;
    int tx = 0;
    int ty = 0;
    if (!project_to_screen(this->ccrp_symbol_point, tx, ty)) {
        return;
    }
    if (this->is_3d_cockpit == false) {
        tx = tx - hudCenter.x + hud_center_x + hudTopLeft.x;
        ty = ty - hudCenter.y + hud_center_y + hudTopLeft.y;
    }
    fb->lineWithBox(fpm.x, fpm.y, tx, ty, 223, bx1, bx2, by1, by2);
    if (tx >= bx1 && tx <= bx2 && ty >= by1 && ty <= by2) {
        fb->circle_slow(tx, ty, 4, 223);
    }
    if (!this->ccrp_designated) {
        return;
    }
    const float L = 8.0f;
    float roll = tenthOfDegreeToRad(this->player_plane->twist);
    int dx = (int) (cosf(roll) * L);
    int dy = (int) (sinf(roll) * L);
    int mx = tx + (fpm.x - tx) / 2;
    int my = ty + (fpm.y - ty) / 2;
    fb->lineWithBox(mx + dx, my + dy, mx - dx, my - dy, 223, bx1, bx2, by1, by2);
    float r = (std::min)(this->ccrp_miss / 600.0f, 1.0f);
    int my2 = my - (int) ((float) (my - fpm.y) * r);
    fb->lineWithBox(mx + dx, my2 + dy, mx - dx, my2 - dy, 223, bx1, bx2, by1, by2);
}

void SCCockpit::RenderMFDSWeapon(Point2D pmfd_right, FrameBuffer *fb = nullptr) {
    if (this->cockpit->MONI.SHAP.data == nullptr) {
        return;
    }
    if (!fb) {
        fb = VGA.getFrameBuffer();
    }
    std::string txt;
    this->RenderMFDS(pmfd_right, fb);
    Point2D pmfd_right_center = {pmfd_right.x + this->cockpit->MONI.SHAP.GetWidth() / 2,
                                 pmfd_right.y + this->cockpit->MONI.SHAP.GetHeight() / 2};
    Point2D pmfd_right_weapon = {pmfd_right_center.x - this->cockpit->MONI.MFDS.WEAP.ARTS.GetShape(0)->GetWidth() / 2,
                                 pmfd_right_center.y - 10 - this->cockpit->MONI.MFDS.WEAP.ARTS.GetShape(0)->GetHeight() / 2};
    this->cockpit->MONI.MFDS.WEAP.ARTS.GetShape(0)->SetPosition(&pmfd_right_weapon);
    fb->drawShape(this->cockpit->MONI.MFDS.WEAP.ARTS.GetShape(0));
    std::unordered_map<int, int> weapons_shape = {
        {1, 1},
        {2, 1},
        {3, 5},
        {4, 7},
        {5, 9},
        {6, 11},
        {7, 13},    
        {8, 15},
        {9, 3}
    };
    if (this->player_plane->object->entity->hpts.size() > 1) {
        for (int indice = 1; indice < this->player_plane->object->entity->hpts.size() / 2 + 1; indice++) {
            if (this->player_plane->weaps_load[indice] == nullptr) {
                continue;
            }
            int weapon_id = this->player_plane->weaps_load[indice]->objct->wdat->weapon_id;
            int nb_weap = this->player_plane->weaps_load[indice]->nb_weap;
            int i = 4 - indice;
            int selected = !this->player_plane->no_store && indice == this->player_plane->selected_weapon;
            RLEShape *shape = this->cockpit->MONI.MFDS.WEAP.ARTS.GetShape(weapons_shape[weapon_id] + selected);
            int32_t s_width = shape->GetWidth();
            int32_t s_height = shape->GetHeight();

            if (nb_weap > 0) {
                Point2D pmfd_right_weapon_hp = {pmfd_right_center.x - 15 - s_width / 2 - i * 9,
                                                pmfd_right_center.y - 18 - s_height / 2 + i * 9};
                shape->SetPosition(&pmfd_right_weapon_hp);
                fb->drawShape(shape);
                txt = std::to_string(nb_weap);
                Point2D pmfd_right_weapon_hp_text = {pmfd_right_weapon_hp.x + s_width / 2 + 1,
                                                     pmfd_right_weapon_hp.y + s_height};
                fb->printText(this->big_font, &pmfd_right_weapon_hp_text, (char *)txt.c_str(), 0, 0,
                              (uint32_t)txt.length(), 1, 2);
            }
            if (this->player_plane->weaps_load[this->player_plane->object->entity->hpts.size() - indice] == nullptr) {
                continue;
            }
            nb_weap = this->player_plane->weaps_load[this->player_plane->object->entity->hpts.size() - indice]->nb_weap;
            selected = !this->player_plane->no_store && 9 - indice == this->player_plane->selected_weapon;
            shape = this->cockpit->MONI.MFDS.WEAP.ARTS.GetShape(weapons_shape[weapon_id] + selected);
            if (nb_weap > 0) {
                Point2D pmfd_right_weapon_hp_left = {pmfd_right_center.x + 13 - s_width / 2 + i * 9,
                                                     pmfd_right_center.y - 18 - s_height / 2 + i * 9};
                shape->SetPosition(&pmfd_right_weapon_hp_left);
                fb->drawShape(shape);
                txt = std::to_string(nb_weap);
                Point2D pmfd_right_weapon_hp_text_left = {pmfd_right_weapon_hp_left.x + s_width / 2 - 1,
                                                          pmfd_right_weapon_hp_left.y + s_height};
                fb->printText(this->big_font, &pmfd_right_weapon_hp_text_left, (char *)txt.c_str(), 0, 0,
                              (uint32_t)txt.length(), 1, 2);
            }
        }
    }

    int sel_weapon_id = 0;
    int sel_nb_weap = 0;
    if (!this->player_plane->no_store &&
        this->player_plane->weaps_load[this->player_plane->selected_weapon] != nullptr) {
        sel_weapon_id =this->player_plane->weaps_load[this->player_plane->selected_weapon]->objct->wdat->weapon_id;
        for (auto weap : this->player_plane->weaps_load) {
            if (weap != nullptr && weap->objct->wdat->weapon_id == sel_weapon_id) {
                sel_nb_weap += weap->nb_weap;
            }
        }
    }

    Point2D pmfd_right_weapon_gun{pmfd_right_weapon.x - 8 + this->cockpit->MONI.MFDS.WEAP.ARTS.GetShape(0)->GetWidth() / 2,
                                  pmfd_right_weapon.y};
    txt = std::to_string(sel_nb_weap);
    fb->printText(this->big_font, &pmfd_right_weapon_gun, (char *)txt.c_str(), 0, 0, (uint32_t)txt.length(), 1, 2);

    Point2D pmfd_right_weapon_radar{pmfd_right_weapon.x, pmfd_right_weapon.y};
    fb->printText(this->big_font, &pmfd_right_weapon_radar, const_cast<char *>("NORM"), 0, 0, 4, 1, 2);

    Point2D pmfd_right_weapon_selected{pmfd_right_weapon.x + 12 + this->cockpit->MONI.MFDS.WEAP.ARTS.GetShape(0)->GetWidth() / 2,
                                       pmfd_right_weapon.y};
    fb->printText(this->big_font, &pmfd_right_weapon_selected, (char *)weapon_names[static_cast<weapon_ids>(sel_weapon_id)].c_str(), 0, 0, (uint32_t)weapon_names[static_cast<weapon_ids>(sel_weapon_id)].length(), 1, 2);

    Point2D pmfd_right_weapon_chaff{pmfd_right_weapon.x - 7 + this->cockpit->MONI.MFDS.WEAP.ARTS.GetShape(0)->GetWidth() / 2,
                                    pmfd_right_weapon.y * 9};
    std::string chaff_count = "C:"+std::to_string(this->player_plane->chaffs);
    std::string flare_count = "F:"+std::to_string(this->player_plane->flares);
    fb->printText(this->big_font, &pmfd_right_weapon_chaff, (char *)chaff_count.c_str(), 0, 0, 4, 1, 2);

    Point2D pmfd_right_weapon_flare{pmfd_right_weapon.x - 7 +
                                        this->cockpit->MONI.MFDS.WEAP.ARTS.GetShape(0)->GetWidth() / 2,
                                    pmfd_right_weapon.y * 9};
    fb->printText(this->big_font, &pmfd_right_weapon_flare, (char *)flare_count.c_str(), 0, 0, 4, 1, 2);
}

// STRIKE.EXE radar (IDA seg030:00A4 / 0A26): once RADAR has taken any damage the radar finds no contacts and its
// screen shows static (7 random dots in the middle 3/4 and a rolling line each frame).
void SCCockpit::radarScreen(Point2D pmfd_left, int &left, int &top, int &width, int &height) {
    const std::vector<uint8_t> &info = this->cockpit->MONI.INFO;
    if (info.size() >= 15) {
        left = pmfd_left.x + (int16_t) (info[7] | (info[8] << 8));
        top = pmfd_left.y + (int16_t) (info[9] | (info[10] << 8));
        width = (int16_t) (info[11] | (info[12] << 8));
        height = (int16_t) (info[13] | (info[14] << 8));
        if (width > 0 && height > 0) {
            return;
        }
    }
    left = pmfd_left.x;
    top = pmfd_left.y;
    width = this->cockpit->MONI.SHAP.GetWidth();
    height = this->cockpit->MONI.SHAP.GetHeight();
}

bool SCCockpit::radarStatic(Point2D pmfd_left, FrameBuffer *fb) {
    if (this->player_plane == nullptr || !this->player_plane->systemDamaged("RADAR")) {
        return false;
    }
    int w = this->cockpit->MONI.SHAP.GetWidth();
    int h = this->cockpit->MONI.SHAP.GetHeight();
    int bw = w - w / 4;
    int bh = h - h / 4;
    int x0 = pmfd_left.x + bw / 4;
    int y0 = pmfd_left.y + bh / 4;
    for (int i = 0; i < 7 && bw > 0 && bh > 0; i++) {
        fb->plot_pixel(x0 + std::rand() % bw, y0 + std::rand() % bh, 223);
    }
    this->radar_static_line = (this->radar_static_line + 3) % (h > 0 ? h : 1);
    fb->line(pmfd_left.x + 4, pmfd_left.y + this->radar_static_line, pmfd_left.x + w - 4,
             pmfd_left.y + this->radar_static_line, 223);
    return true;
}

void SCCockpit::RenderMFDSRadar(Point2D pmfd_left, float range, int mode, FrameBuffer *fb = nullptr) {
    if (!fb) {
        fb = VGA.getFrameBuffer();
    }
    switch (mode) {
    case RadarMode::AARD:
        this->RenderMFDSRadarImplementation(pmfd_left, range, "AIR", true, fb);
        break;
    case RadarMode::AGRD:
        this->RenderMFDSRadarImplementation(pmfd_left, range, "GND", false, fb);
        break;
    case RadarMode::ASST: {
        // Single-target track (+1Bh == 1, seg030:0199..01D9): the same B-scope as the search mode with only the
        // target drawn, auto-ranged to it every frame. dist = whole nm of the 3D offset; at or beyond the AARD
        // maximum the scan stops (loc_1D925, nothing drawn). Else the range starts at max / 8 and doubles while
        // range - 2 < dist; it is stored as the shown range (+1Fh) and the working range (+21h, nm x 1852, no x2), so
        // it stays when the track ends. (The engine had a centred plan view at the full range here.)
        if (this->current_target != nullptr && this->player != nullptr) {
            this->radarRange();
            Vector3D d = this->current_target->position - this->player->position;
            int dist_nm = (int) (d.Length() / 1852.0f);
            int max_nm = this->airRadarMaxNm();
            if (max_nm > dist_nm) {
                int si = (std::max)(1, max_nm >> 3);
                while (si - 2 < dist_nm) {
                    si <<= 1;
                }
                this->air_range_nm = si;
                this->air_range_doubled = false;
            }
        }
        // the mode label reads "STT" (seg030:11C4)
        this->RenderMFDSRadarImplementation(pmfd_left, this->radarRange(), "STT", true, fb);
        break;
    }
    case RadarMode::AFRD:
        break;
    default:
        break;
    }
}

void SCCockpit::RenderMFDSRadarSingleTargetImplementation(Point2D pmfd_left, float range, const char *mode_name, bool air_mode,
                                              FrameBuffer *fb = nullptr) {
    if (!fb) {
        fb = VGA.getFrameBuffer();
    }
    // Calcul des positions et dimensions
    Point2D pmfd_center = {
        pmfd_left.x + this->cockpit->MONI.SHAP.GetWidth() / 2,
        pmfd_left.y + this->cockpit->MONI.SHAP.GetHeight() / 2,
    };
    this->RenderMFDS(pmfd_left, fb);

    // Dimensions du radar
    Point2D radar_size = {100, 80};
    Point2D bottom_right = {pmfd_left.x + radar_size.x, pmfd_left.y + radar_size.y};

    // Choisir les ressources en fonction du mode
    auto &radar_arts = this->cockpit->MONI.MFDS.AARD.ARTS;
    int bg_shape_index = 3;

    // Position du fond du radar
    Point2D radar_bg_pos = pmfd_left;

    
    radar_bg_pos.x += this->cockpit->MONI.SHAP.GetWidth() / 2 - radar_arts.GetShape(bg_shape_index)->GetWidth() / 2;
    
    radar_bg_pos.y += this->cockpit->MONI.SHAP.GetHeight() / 2 - radar_arts.GetShape(bg_shape_index)->GetHeight() / 2;

    // Dessine le fond du radar
    radar_arts.GetShape(bg_shape_index)->SetPosition(&radar_bg_pos);
    fb->drawShape(radar_arts.GetShape(bg_shape_index));

    // Affiche les infos textuelles
    Point2D pmfd_text = {radar_bg_pos.x + 10, radar_bg_pos.y + 2};
    // range label: the air radar prints its range in nautical miles, the ground radar its zoom ("%dx", raw 0x7552a)
    this->radarRange();
    std::string rzoom_str = this->radar_mode == RadarMode::AGRD ? std::to_string(this->gnd_zoom) + "x"
                                                                : std::to_string(this->air_range_nm);
    fb->printText(this->big_font, &pmfd_text, (char *)rzoom_str.c_str(), 0, 0, (int)rzoom_str.length(), 1, 2);

    std::string mode_text = " " + std::string(mode_name) + " ";
    fb->printText(this->big_font, &pmfd_text, const_cast<char *>(mode_text.c_str()), 0, 0, (int)mode_text.length(), 2, 2);
    if (this->radarStatic(pmfd_left, fb)) {
        return;
    }

    // Position du joueur comme centre du radar
    Vector2D center = {this->player->position.x, this->player->position.z};

    // Préparation pour la rotation
    int heading = (int)this->heading;
    heading = (heading) % 360;
    float headingRad = heading / 180.0f * (float)M_PI;

    // Fonction pour dessiner un contact sur le radar
    auto drawContact = [&](SCMissionActors *object, bool isFriendly, bool isDestroyed) {
        // Vérifier si l'entité correspond au mode actuel
        bool valid_entity;
        if (!object->is_active)
            return;

        Vector2D objPos = {object->object->position.x, object->object->position.z};

        // Rotation selon le heading du joueur
        Vector2D rotatedPos = objPos.rotateAroundPoint(center, -headingRad);
        Vector2D relativePos = {rotatedPos.x - center.x, rotatedPos.y - center.y};

        // Vérification de la distance
        float distance = sqrtf(relativePos.x * relativePos.x + relativePos.y * relativePos.y);
        if (distance >= range)
            return;

        // Échelle et position sur l'écran
        float scale = 60.0f / range;
        Point2D screenPos = {pmfd_center.x + (int)(relativePos.x * scale),
                             pmfd_center.y + (int)(relativePos.y * scale)};

        // Vérifie si le contact est dans les limites du MFD
        if (screenPos.x <= pmfd_left.x || screenPos.x >= pmfd_left.x + this->cockpit->MONI.SHAP.GetWidth() ||
            screenPos.y <= pmfd_left.y || screenPos.y >= pmfd_left.y + this->cockpit->MONI.SHAP.GetHeight())
            return;

        // Sélectionne l'icône appropriée
        int iconIndex;
        
        iconIndex = 10;
    
        // Dessine l'icône
        radar_arts.GetShape(iconIndex)->SetPosition(&screenPos);
        fb->drawShapeWithBox(radar_arts.GetShape(iconIndex), pmfd_left.x, bottom_right.x, pmfd_left.y, bottom_right.y);
        Point2D targetPos = {screenPos.x - 2, screenPos.y - 1};
        std::string altitude_str = std::to_string((int)object->object->position.y);
        std::string heading_str = std::to_string((int)object->object->azymuth);
        std::string speed_str = std::to_string(object->plane != nullptr ? (int)object->plane->airspeed: 0);
        Point2D textPos = {targetPos.x + 10, targetPos.y};
        fb->printText(this->big_font, &textPos, (char *)altitude_str.c_str(), 0, 0, (uint32_t)altitude_str.length(), 1, 1);
        textPos.x = targetPos.x + 10;
        textPos.y = textPos.y + 6;
        fb->printText(this->big_font, &textPos, (char *)heading_str.c_str(), 0, 0, (uint32_t)heading_str.length(), 1, 1);
        textPos.x = targetPos.x + 10;
        textPos.y = textPos.y + 6;
        fb->printText(this->big_font, &textPos, (char *)speed_str.c_str(), 0, 0, (uint32_t)speed_str.length(), 1, 1);
    };

    // Dessine les ennemis 
    for (auto actor : this->current_mission->enemies) {
        if (actor->object == this->current_target) {
            drawContact(actor, false, actor->is_destroyed);
        }
    }

    // Dessine les alliés (sauf le joueur)
    for (auto actor : this->current_mission->friendlies) {
        if (actor->object == this->current_target) {
            drawContact(actor, true, actor->is_destroyed);
        }
    }
}

void SCCockpit::RenderMFDSRadarImplementation(Point2D pmfd_left, float range, const char *mode_name, bool air_mode,
                                              FrameBuffer *fb = nullptr) {
    if (!fb) {
        fb = VGA.getFrameBuffer();
    }
    // Calcul des positions et dimensions
    Point2D pmfd_center = {
        pmfd_left.x + this->cockpit->MONI.SHAP.GetWidth() / 2,
        pmfd_left.y + this->cockpit->MONI.SHAP.GetHeight() / 2,
    };
    this->RenderMFDS(pmfd_left, fb);

    // Dimensions du radar
    Point2D radar_size = {100, 80};
    Point2D bottom_right = {pmfd_left.x + radar_size.x, pmfd_left.y + radar_size.y};

    // Choisir les ressources en fonction du mode
    auto &radar_arts = air_mode ? this->cockpit->MONI.MFDS.AARD.ARTS : this->cockpit->MONI.MFDS.AGRD.ARTS;
    int bg_shape_index = air_mode ? 4 : 1;

    // Position du fond du radar
    Point2D radar_bg_pos = pmfd_left;

    if (air_mode) {
        radar_bg_pos.x +=
            -5 + this->cockpit->MONI.SHAP.GetWidth() / 2 - radar_arts.GetShape(bg_shape_index)->GetWidth() / 2;
    } else {
        radar_bg_pos.x += this->cockpit->MONI.SHAP.GetWidth() / 2 - radar_arts.GetShape(bg_shape_index)->GetWidth();
    }

    radar_bg_pos.y += this->cockpit->MONI.SHAP.GetHeight() / 2 - radar_arts.GetShape(bg_shape_index)->GetHeight() / 2;

    // Dessine le fond du radar
    if (air_mode) {
        // seg030:0B85..0C00: without the 360 radar option the air radar's background is AARD shape 3 (the scales
        // with the elevation marks and the "^v^" centre) at the screen rectangle's corner, and over it the attitude
        // line; shape 4 (the aircraft in the middle) is the 360 radar's (loc_1DF2B)
        bool radar_360_bg = SCGameOptions::get(SCGameOptions::AA_RADAR_360);
        int sl, st, sw, sh;
        this->radarScreen(pmfd_left, sl, st, sw, sh);
        RLEShape *bg = radar_arts.GetShape(radar_360_bg ? 4 : 3);
        Point2D bg_pos = {sl, st};
        bg->SetPosition(&bg_pos);
        fb->drawShape(bg);
        if (!radar_360_bg) {
            // attitude line (seg030:0C00..0FF0): d = the HUD horizon's direction (roll only), c = the screen's
            // centre, W its width; lines c-d*3W/8 -> c-d*W/7 and c+d*3W/8 -> c+d*W/7, and at both outer ends a tick
            // of W/28 at right angles (down when level), in the AARD INFO colour (+1Ch, byte 6)
            const std::vector<uint8_t> &info = this->cockpit->MONI.MFDS.AARD.INFO;
            uint8_t colour = info.size() >= 7 ? info[6] : 0xDE;
            float r = this->roll * (float) M_PI / 180.0f;
            float dx = cosf(r), dy = sinf(r);
            float cx = (float) sl + (float) sw / 2.0f, cy = (float) st + (float) sh / 2.0f;
            float a = (float) sw / 7.0f, b = (float) sw * 3.0f / 8.0f;
            float tx = dy * a / 4.0f, ty = -dx * a / 4.0f;
            int ox1 = (int) (cx - dx * b), oy1 = (int) (cy - dy * b);
            int ix1 = (int) (cx - dx * a), iy1 = (int) (cy - dy * a);
            int ox2 = (int) (cx + dx * b), oy2 = (int) (cy + dy * b);
            int ix2 = (int) (cx + dx * a), iy2 = (int) (cy + dy * a);
            int bx1 = sl, bx2 = sl + sw, by1 = st, by2 = st + sh;
            fb->lineWithBox(ox1, oy1, ix1, iy1, colour, bx1, bx2, by1, by2);
            fb->lineWithBox(ox2, oy2, ix2, iy2, colour, bx1, bx2, by1, by2);
            fb->lineWithBox((int) (ox1 - tx), (int) (oy1 - ty), ox1, oy1, colour, bx1, bx2, by1, by2);
            fb->lineWithBox((int) (ox2 - tx), (int) (oy2 - ty), ox2, oy2, colour, bx1, bx2, by1, by2);
        }
    } else {
        radar_arts.GetShape(bg_shape_index)->SetPosition(&radar_bg_pos);
        fb->drawShape(radar_arts.GetShape(bg_shape_index));
    }

    // Affiche les infos textuelles
    Point2D pmfd_text = {radar_bg_pos.x + 10, radar_bg_pos.y + 2};
    // range label: the air radar prints its range in nautical miles, the ground radar its zoom ("%dx", raw 0x7552a)
    this->radarRange();
    std::string rzoom_str = this->radar_mode == RadarMode::AGRD ? std::to_string(this->gnd_zoom) + "x"
                                                                : std::to_string(this->air_range_nm);
    fb->printText(this->big_font, &pmfd_text, (char *)rzoom_str.c_str(), 0, 0, (int)rzoom_str.length(), 1, 2);

    // "AIR 360" / "GND 360" with the 360 radar option (byte_7235B, raw 0x1ed43 / 0x1f7de)
    bool radar_360 = SCGameOptions::get(SCGameOptions::AA_RADAR_360);
    std::string mode_text = " " + std::string(mode_name) + (radar_360 ? " 360 " : " ");
    fb->printText(this->big_font, &pmfd_text, const_cast<char *>(mode_text.c_str()), 0, 0, (int)mode_text.length(), 2,
                  2);

    if (this->radarStatic(pmfd_left, fb)) {
        return;
    }

    // Position du joueur comme centre du radar
    Vector2D center = {this->player->position.x, this->player->position.z};

    // Préparation pour la rotation
    int heading = (int)this->heading;
    heading = (heading + 360) % 360;
    float headingRad = heading / 180.0f * (float)M_PI;

    bool stt_shown = false;
    // Fonction pour dessiner un contact sur le radar
    auto drawContact = [&](SCMissionActors *object, bool isFriendly, bool isDestroyed) {
        // Vérifier si l'entité correspond au mode actuel
        bool valid_entity;
        if (!object->is_active)
            return;
        // single-target track (loc_1D135): only the player's target is drawn
        if (this->radar_mode == RadarMode::ASST && object->object != this->current_target)
            return;
        if (air_mode) {
            valid_entity = (object->object->entity->entity_type == EntityType::jet);
        } else {
            valid_entity = (object->object->entity->entity_type == EntityType::ground ||
                            object->object->entity->entity_type == EntityType::ornt ||
                            object->object->entity->entity_type == EntityType::swpn ||
                            object->object->entity->entity_type == EntityType::ship ||
                            object->object->entity->entity_type == EntityType::carr ||
                            object->object->entity->entity_type == EntityType::lson);
        }

        if (!valid_entity)
            return;

        Point2D screenPos;
        if (air_mode && this->player_plane != nullptr) {
            // seg030 radar scan (raw 0x1e5ca..0x1e62d, IDA seg030:03E7..0715): without the "360 radar" option
            // ([0x510b], off in the shipped defaults) the air radar is a B-scope. A contact shows only ahead of the
            // aircraft, within range, and within the AARD half-angle (INFO word 9 / 2; F-16: 60 degrees) off the
            // nose, measured in the horizontal plane. It is drawn at x = centre +- angle * width / (2 * scan width)
            // (to the side of the contact) and y = bottom - distance ahead * height / range.
            float fx = this->player_plane->forward.x;
            float fz = this->player_plane->forward.z;
            float flen = sqrtf(fx * fx + fz * fz);
            if (flen < 1e-4f) {
                return;
            }
            fx /= flen;
            fz /= flen;
            float dx = object->object->position.x - this->player->position.x;
            float dz = object->object->position.z - this->player->position.z;
            float ahead = fx * dx + fz * dz;
            float lateral = -fz * dx + fx * dz;
            float off_nose = radToDegree(atan2f(fabsf(lateral), ahead));
            // seg030:03EC / loc_1D671: the range test uses the length of the whole offset, altitude included
            // ([bp-1Ch] = |rotated offset|), not its horizontal part
            float dy = object->object->position.y - this->player->position.y;
            float distance = sqrtf(dx * dx + dy * dy + dz * dz);
            int half_angle = this->radarHalfAngle();
            // the MFD's screen rectangle ([di+4] +0x3B..+0x41)
            int left, top, width, height;
            this->radarScreen(pmfd_left, left, top, width, height);
            int bottom = top + height - 1;
            int range_m = (int) range;
            if (radar_360) {
                // 360 radar (loc_1D671): a plan view centred on the aircraft, every contact within range all round,
                // at range / (half the width or height) whole metres per pixel (idiv), the 8.8 result floored
                if (distance > range) {
                    return;
                }
                int mpp_x = (std::max)(1, range_m / (width / 2));
                int mpp_y = (std::max)(1, range_m / (height / 2));
                screenPos.x = (int) floorf((float) (left + width / 2) + lateral / (float) mpp_x);
                screenPos.y = (int) floorf((float) (top + height / 2) - ahead / (float) mpp_y);
            } else {
            if (ahead <= 0.0f || distance > range) {
                return;
            }
            // seg030:0436: the angle off the nose is kept in whole degrees ([bp-37h]) and shown if <= [di+29h]
            int angle = (int) off_nose;
            if (angle > half_angle) {
                return;
            }
            // seg030:0620: whole degrees per pixel = 2 * scan width ([di+27h], twice the half angle) / screen width,
            // then x = centre +- angle / that, y = bottom - ahead / (range / height whole metres per pixel), floored
            int deg_per_px = (std::max)(1, (4 * half_angle) / width);
            int mpp = (std::max)(1, range_m / height);
            float centre = (float) (left + width / 2);
            screenPos.x = (int) floorf(centre + (lateral > 0.0f ? 1.0f : -1.0f) * (float) angle / (float) deg_per_px);
            screenPos.y = (int) floorf((float) bottom - ahead / (float) mpp);
            }
        } else if (!air_mode && this->player_plane != nullptr) {
            // Ground radar (seg030 loc_1E2FB, IDA seg030:13EB..1B0F): heading-up picture of every ground object,
            // the aircraft at the bottom centre of the MFD (at the centre with the "360 radar" option), at
            // range / min(width, height) metres per pixel. With the SMART RADAR option off (byte_7235C, default) an
            // object is a single dot in the AGRD INFO colour, or a 2x2 mark when its footprint is over 40 m; with it
            // on (loc_1E9C3) it is an AGRD symbol by class and side: a moving vehicle 5 (enemy) or 2, anything else
            // 4 (enemy) or 3.
            float fx = this->player_plane->forward.x;
            float fz = this->player_plane->forward.z;
            float flen = sqrtf(fx * fx + fz * fz);
            if (flen < 1e-4f) {
                return;
            }
            fx /= flen;
            fz /= flen;
            float dx = object->object->position.x - this->player->position.x;
            float dz = object->object->position.z - this->player->position.z;
            float ahead = fx * dx + fz * dz;
            float lateral = -fz * dx + fx * dz;
            int left, top, width, height;
            this->radarScreen(pmfd_left, left, top, width, height);
            float metres_per_pixel = range / (float) std::min(width, height);
            int sx = left + width / 2 + (int) (lateral / metres_per_pixel);
            // the aircraft sits at the bottom centre, or at the centre with the 360 radar (loc_1E54A)
            int origin_y = radar_360 ? top + height / 2 : top + height - 1;
            int sy = origin_y - (int) (ahead / metres_per_pixel);
            if (sx <= left || sx + 1 >= left + width || sy <= top || sy + 1 >= top + height) {
                return;
            }
            if (SCGameOptions::get(SCGameOptions::SMART_RADAR)) {
                bool vehicle = object->object->entity != nullptr &&
                               object->object->entity->entity_type == EntityType::object_mobile;
                bool enemy = object->team_id == 255;
                int symbol = vehicle ? (enemy ? 5 : 2) : (enemy ? 4 : 3);
                RLEShape *shape = radar_arts.GetShape(symbol);
                if (shape != nullptr) {
                    Point2D symbol_pos = {sx, sy};
                    shape->SetPosition(&symbol_pos);
                    fb->drawShapeWithBox(shape, pmfd_left.x, bottom_right.x, pmfd_left.y, bottom_right.y);
                }
            } else {
            const std::vector<uint8_t> &info = this->cockpit->MONI.MFDS.AGRD.INFO;
            uint8_t colour = info.size() >= 7 ? info[6] : 0xDE;
            bool big = false;
            BoudingBox *bb = object->object->entity != nullptr ? object->object->entity->GetBoudingBpx() : nullptr;
            if (bb != nullptr) {
                big = (bb->max.x - bb->min.x) > 40.0f || (bb->max.z - bb->min.z) > 40.0f;
            }
            if (big) {
                fb->line(sx, sy, sx + 1, sy + 1, colour);
                fb->line(sx + 1, sy, sx, sy + 1, colour);
            } else {
                fb->plot_pixel(sx, sy, colour);
            }
            }
            if (object->object == this->current_target) {
                Point2D targetPos = {sx - 2, sy - 1};
                this->cockpit->MONI.MFDS.AARD.ARTS.GetShape(2)->SetPosition(&targetPos);
                fb->drawShapeWithBox(this->cockpit->MONI.MFDS.AARD.ARTS.GetShape(2), pmfd_left.x, bottom_right.x,
                                     pmfd_left.y, bottom_right.y);
            }
            return;
        } else {
            return;
        }

        // Vérifie si le contact est dans les limites du MFD
        int screen_left, screen_top, screen_width, screen_height;
        this->radarScreen(pmfd_left, screen_left, screen_top, screen_width, screen_height);
        if (screenPos.x < screen_left || screenPos.x >= screen_left + screen_width ||
            screenPos.y < screen_top || screenPos.y >= screen_top + screen_height)
            return;

        // Single-target track (seg030:11C4..12DF): the target is drawn as AARD shape 10, the diamond (shape 1 when
        // the contact entry's +7 flag is set, a case not mapped), without the target brackets; its data block is
        // printed after the contacts
        if (air_mode && this->radar_mode == RadarMode::ASST && object->object == this->current_target) {
            RLEShape *diamond = radar_arts.GetShape(10);
            if (diamond != nullptr) {
                diamond->SetPosition(&screenPos);
                fb->drawShapeWithBox(diamond, pmfd_left.x, bottom_right.x, pmfd_left.y, bottom_right.y);
            }
            stt_shown = true;
            return;
        }

        // Sélectionne l'icône appropriée
        int iconIndex;
        if (air_mode) {
            // SMART RADAR (byte_7235C, seg030:10E0): off, every contact is symbol 0; on, the symbol tells the side
            if (!SCGameOptions::get(SCGameOptions::SMART_RADAR)) {
                iconIndex = 0;
            } else if (isFriendly) {
                iconIndex = isDestroyed ? 8 : 9;
            } else {
                iconIndex = isDestroyed ? 5 : 0;
            }
        } else {
            // En mode sol, tous les icônes sont les mêmes (index 3)
            iconIndex = 3;
        }

        // Dessine l'icône
        radar_arts.GetShape(iconIndex)->SetPosition(&screenPos);
        fb->drawShapeWithBox(radar_arts.GetShape(iconIndex), pmfd_left.x, bottom_right.x, pmfd_left.y, bottom_right.y);

        // Si c'est la cible actuelle, dessine le marqueur de cible
        if (object->object == this->current_target) {
            Point2D targetPos = {screenPos.x - 2, screenPos.y - 1};
            // Utilise toujours l'icône de cible du mode air
            this->cockpit->MONI.MFDS.AARD.ARTS.GetShape(2)->SetPosition(&targetPos);
            fb->drawShapeWithBox(this->cockpit->MONI.MFDS.AARD.ARTS.GetShape(2), pmfd_left.x, bottom_right.x,
                                 pmfd_left.y, bottom_right.y);
        }
    };

    // Ground radar map pass (sub_37A9C, called from seg030:172F before the contacts): for each terrain block in view
    // the original draws the block's objects (sub_36F47 -> sub_37069, the dots and 2x2 marks drawn by drawContact
    // below) and then the block's airfield overlay (sub_32526 -> Model_RenderMain mode 2 -> sub_31DA0 ->
    // sub_2FCC8): every .TRI triangle, seen from above at the radar scale, filled in the same AGRD INFO colour.
    if (!air_mode && this->player_plane != nullptr && this->current_mission->area != nullptr) {
        float fx = this->player_plane->forward.x;
        float fz = this->player_plane->forward.z;
        float flen = sqrtf(fx * fx + fz * fz);
        if (flen >= 1e-4f) {
            fx /= flen;
            fz /= flen;
            int left, top, width, height;
            this->radarScreen(pmfd_left, left, top, width, height);
            float metres_per_pixel = range / (float) std::min(width, height);
            int origin_x = left + width / 2;
            int origin_y = radar_360 ? top + height / 2 : top + height - 1;
            const std::vector<uint8_t> &info = this->cockpit->MONI.MFDS.AGRD.INFO;
            uint8_t colour = info.size() >= 7 ? info[6] : 0xDE;
            auto project = [&](const AoVPoints &v, int &sx, int &sy) {
                float dx = (float) v.x - this->player->position.x;
                float dz = (float) v.z - this->player->position.z;
                float ahead = fx * dx + fz * dz;
                float lateral = -fz * dx + fx * dz;
                float px = lateral / metres_per_pixel;
                float py = ahead / metres_per_pixel;
                // sub_2FCC8 drops a triangle whose corner lands over 0x800 pixels away
                if (fabsf(px) > 2048.0f || fabsf(py) > 2048.0f) {
                    return false;
                }
                sx = origin_x + (int) px;
                sy = origin_y - (int) py;
                return true;
            };
            for (const AreaOverlay &ov : this->current_mission->area->objectOverlay) {
                if (ov.vertices == nullptr || ov.nbTriangles <= 0) {
                    continue;
                }
                for (uint16_t index : ov.drawList) {
                    const AreaOverlayTriangles &tri = ov.trianles[index];
                    int x[3], y[3];
                    bool visible = true;
                    for (int k = 0; k < 3 && visible; k++) {
                        visible = project(ov.vertices[tri.verticesIdx[k]], x[k], y[k]);
                    }
                    if (!visible) {
                        continue;
                    }
                    fillTriangleClipped(fb, x[0], y[0], x[1], y[1], x[2], y[2], colour, left, left + width, top,
                                        top + height);
                }
            }
        }
    }

    // Dessine les ennemis
    for (auto actor : this->current_mission->enemies) {
        drawContact(actor, false, actor->is_destroyed);
    }

    // Dessine les alliés (sauf le joueur)
    for (auto actor : this->current_mission->friendlies) {
        if (actor != this->current_mission->player) {
            drawContact(actor, true, actor->is_destroyed);
        }
    }

    // Single-target track data block (seg030:04A0..05EB computes, 11D7..12AB prints), when the target is on the scope:
    //   AL%02d at (60, 0)   target altitude, thousands of feet (dword_70450 m -> ft), not below 0
    //   HD%03d at (51, 34)  heading of the target's velocity, 0..359
    //   SP%03dK at (51, 40) target speed in knots (dword_7048D)
    //   AS%03d at (51, 46)  aspect: angle between the target's velocity and the line from it to the player,
    //                       negative when the velocity's azimuth is less than 180 degrees past that line's
    if (stt_shown && this->current_target != nullptr && this->player != nullptr) {
        Vector3D tvel = {0.0f, 0.0f, 0.0f};
        if (this->current_target_actor != nullptr && this->current_target_actor->plane != nullptr) {
            tvel = this->current_target_actor->plane->worldVelocity();
        }
        auto azimuth = [](float x, float z) {
            int a = (int) floorf(radToDegree(atan2f(x, -z)));
            return ((a % 360) + 360) % 360;
        };
        int al = (int) (this->current_target->position.y * 3.2808399f) / 1000;
        if (al < 0) {
            al = 0;
        }
        int hd = azimuth(tvel.x, tvel.z);
        int sp = (int) (tvel.Length() * 1.9438445f);
        Vector3D los = this->player->position - this->current_target->position;
        float vl = tvel.Length(), ll = los.Length();
        int as = 0;
        if (vl > 1e-3f && ll > 1e-3f) {
            float c = (std::clamp)(tvel.DotProduct(&los) / (vl * ll), -1.0f, 1.0f);
            as = (int) radToDegree(acosf(c));
            int diff = azimuth(tvel.x, tvel.z) - azimuth(los.x, los.z);
            if (diff < 0) {
                diff += 360;
            }
            if (diff < 180) {
                as = -as;
            }
        }
        int left, top, width, height;
        this->radarScreen(pmfd_left, left, top, width, height);
        char text[16];
        struct { int x, y; } at[4] = {{60, 0}, {51, 34}, {51, 40}, {51, 46}};
        snprintf(text, sizeof(text), "AL%02d", al);
        Point2D p = {left + at[0].x, top + at[0].y};
        fb->printText(this->big_font, &p, text, 0, 0, (uint32_t) strlen(text), 1, 2);
        snprintf(text, sizeof(text), "HD%03d", hd);
        p = {left + at[1].x, top + at[1].y};
        fb->printText(this->big_font, &p, text, 0, 0, (uint32_t) strlen(text), 1, 2);
        snprintf(text, sizeof(text), "SP%03dK", sp);
        p = {left + at[2].x, top + at[2].y};
        fb->printText(this->big_font, &p, text, 0, 0, (uint32_t) strlen(text), 1, 2);
        snprintf(text, sizeof(text), "AS%03d", as);
        p = {left + at[3].x, top + at[3].y};
        fb->printText(this->big_font, &p, text, 0, 0, (uint32_t) strlen(text), 1, 2);
    }
}
void SCCockpit::RenderRAWSBig(Point2D pmfd_left = {84, 112}, FrameBuffer *fb = nullptr) {
    if (this->cockpit->MONI.INST.RAWS.ZOOM.data == nullptr) {
        return;
    }
    if (!fb) {
        fb = VGA.getFrameBuffer();
    }
    this->raws_debug_lines.clear();
    this->raws_debug_marks.clear();
    Point2D raws_size = {this->cockpit->MONI.INST.RAWS.ZOOM.GetWidth(), this->cockpit->MONI.INST.RAWS.ZOOM.GetHeight()};
    if (this->cockpit->MONI.INST.RAWS.zoom_x != 0 && this->cockpit->MONI.INST.RAWS.zoom_y != 0) {
        if (pmfd_left.x != 0 && pmfd_left.y != 0) {
            pmfd_left.x = this->cockpit->MONI.INST.RAWS.zoom_x;
            pmfd_left.y = this->cockpit->MONI.INST.RAWS.zoom_y;
        }
    }
    Point2D bottom_right = {pmfd_left.x + raws_size.x, pmfd_left.y + raws_size.y};
    this->cockpit->MONI.INST.RAWS.ZOOM.SetPosition(&pmfd_left);
    for (int y = pmfd_left.y; y < bottom_right.y; y++) {
        fb->line(pmfd_left.x, y, bottom_right.x, y, 0);
    }
    
    
    int heading = (int)this->heading;
    heading = (heading) % 360;
    float headingRad = heading / 180.0f * (float)M_PI;
    int rsize = this->cockpit->MONI.INST.RAWS.ZOOM.GetWidth() / 2;
    for (auto contact : this->current_mission->actors) {
        this->IdentifyRAWSContact(contact, fb, headingRad, pmfd_left, raws_size, true, rsize);
    }
    // drawn through the FADE table as GOG's RAWS draw method (2859:0729): the INFO pair's colour is see-through
    {
        const RAWSShape &rw = this->cockpit->MONI.INST.RAWS;
        this->drawShapeFaded(fb, &this->cockpit->MONI.INST.RAWS.ZOOM, rw.has_fade ? rw.fade_first : 0,
                             rw.has_fade ? 1 : 0, rw.fade_row);
    }
    if (this->raws_debug) {
        const RAWSShape &raws = this->cockpit->MONI.INST.RAWS;
        this->RenderRAWSDebug(fb, {pmfd_left.x + (raws.zoom_cx - raws.zoom_x), pmfd_left.y + (raws.zoom_cy - raws.zoom_y)},
                              raws.zoom_r_outer, raws.zoom_r_inner);
    }
}
void SCCockpit::IdentifyRAWSContact(SCMissionActors *contact, FrameBuffer *fb = nullptr, float headingRad = 0.0f, Point2D pmfd_left = {84, 112}, Point2D raws_size = {0, 0}, bool is_zoomed = false, int rsize = 10) {
    if (!fb) {
        fb = VGA.getFrameBuffer();
    }
    // loc_1F5F1: the player's own object is skipped
    if (this->current_mission != nullptr && contact == this->current_mission->player) {
        return;
    }
    if (contact->is_active && contact->object->entity->radar_signature != nullptr) {
        // the flying positions (seg032 loc_1F60C reads the objects' +12h position)
        Vector3D cpos = contact->plane != nullptr ? contact->plane->position : contact->object->position;
        Vector3D ppos = this->player_plane != nullptr ? this->player_plane->position : this->player->position;
        Vector2D contact_pos = {cpos.x, cpos.z};
        Vector2D center = {ppos.x, ppos.z};
        Vector2D roa_dir = {
            contact_pos.x - center.x,
            contact_pos.y - center.y
        };

        float distance = roa_dir.Length();
        roa_dir.Normalize();
        const float max_range = 30000.0f; // 30 km
        // seg032 loc_1F8D8: the symbol is a base picked from the emitter's type (aircraft 10/12/14/16 by radar class,
        // SAM 4/6, AAA 2, radar site 8, type 8 emitters 0), +1 (the bright picture) only while that emitter's owner
        // has the player as its target (+55h / +287h), +18 (sub_1F51C, [bp-0Ch] 12h) on the normal scope, whose
        // symbols 18..35 are the small copies of the zoomed 0..17. The table holds the bright zoomed index.
        int radar_index = 11;
        static std::unordered_map<std::string, int> radar_signature_to_index_zoom = {
            {"747", 11},
            {"A-10", 13},
            {"AWACS", 11},
            {"BOATX", 3},
            {"C130DES", 11},
            {"C130GRN", 11},
            {"CARRIERW", 3},
            {"DESTROYS", 5},
            {"F-15", 17},
            {"F-16DES", 17},
            {"F-16GRAY", 17},
            {"F-18", 17},
            {"F-22", 17},
            {"F-4", 13},
            {"LEARJET", 11},
            {"MIG21", 13},
            {"MIG29", 17},
            {"MIRAGE", 15},
            {"MOBSAMLN", 5},
            {"RDRSTL2", 9},
            {"STASAMLN", 7},
            {"SU27", 17},
            {"TORNCG", 17},
            {"TU-20", 11},
            {"YF23", 17},
            {"ZSU-23", 3},
        };
        auto sig = radar_signature_to_index_zoom.find(contact->object->member_name);
        if (sig != radar_signature_to_index_zoom.end()) {
            radar_index = sig->second;
        }
        radar_index &= ~1; // the dim picture
        if (this->current_mission != nullptr && contact->target != nullptr &&
            contact->target == this->current_mission->player) {
            radar_index += 1;
        }
        if (!is_zoomed) {
            radar_index += 18;
        }
        // SMART RAW SCOPE (byte_7235E, seg032 loc_1F73D): without it an emitter shows only while it points within
        // 60 deg of the player (an aircraft's nose; ground emitters sweep all round and always show); with it every
        // emitter in range shows
        bool shown = true;
        if (!SCGameOptions::get(SCGameOptions::SMART_RAW_SCOPE) && contact->plane != nullptr && distance > 1.0f) {
            Vector3D to_player = {this->player->position.x - contact->object->position.x,
                                  this->player->position.y - contact->object->position.y,
                                  this->player->position.z - contact->object->position.z};
            shown = contact->plane->forward.AngleBetween(to_player) < 60.0f;
        }
        // seg032 loc_1F561: a contact shows within the scope's range (RAWS INFO word 0, in nautical miles: 10 NM,
        // 18520 m). Its offset, turned by the player's heading only, is divided by range / (outer - inner radius)
        // (RAWS +50h/+52h, +38h/+3Ah zoomed) and then pushed out by the inner radius on each axis (x >= centre:
        // +inner, else -inner; y > centre: +inner, else -inner), so nothing is drawn inside the inner ring.
        const RAWSShape &raws = this->cockpit->MONI.INST.RAWS;
        int r_outer = is_zoomed ? raws.zoom_r_outer : raws.norm_r_outer;
        int r_inner = is_zoomed ? raws.zoom_r_inner : raws.norm_r_inner;
        float range = raws.range_nm > 0 ? raws.range_nm * 1852.0f : max_range;
        Point2D centre = {pmfd_left.x + raws_size.x / 2, pmfd_left.y + raws_size.y / 2};
        if (r_outer > r_inner) {
            if (is_zoomed) {
                centre = {pmfd_left.x + (raws.zoom_cx - raws.zoom_x), pmfd_left.y + (raws.zoom_cy - raws.zoom_y)};
            } else {
                centre = {pmfd_left.x + (raws.norm_cx - raws.x), pmfd_left.y + (raws.norm_cy - raws.y)};
            }
        } else {
            r_outer = rsize;
            r_inner = 0;
        }
        if (distance < range && shown) {
            Vector3D fwd = this->player_plane != nullptr ? this->player_plane->forward : Vector3D{0.0f, 0.0f, -1.0f};
            float flen = sqrtf(fwd.x * fwd.x + fwd.z * fwd.z);
            float fx = flen > 0.0f ? fwd.x / flen : 0.0f;
            float fz = flen > 0.0f ? fwd.z / flen : -1.0f;
            float dx = contact_pos.x - center.x;
            float dz = contact_pos.y - center.y;
            float ahead = dx * fx + dz * fz;  // along the nose
            float right = dx * -fz + dz * fx; // to the right of it (north -Z, east +X)
            float per_pixel = range / (float)(r_outer - r_inner);
            int px = (int)floorf((float)centre.x + right / per_pixel);
            int py = (int)floorf((float)centre.y - ahead / per_pixel);
            px += px >= centre.x ? r_inner : -r_inner;
            py += py > centre.y ? r_inner : -r_inner;
            Point2D raw_pos = {px, py};
            this->cockpit->MONI.INST.RAWS.SYMB.GetShape(radar_index)->SetPosition(&raw_pos);
            fb->drawShape(this->cockpit->MONI.INST.RAWS.SYMB.GetShape(radar_index));
            if (this->raws_debug) {
                // debug overlay: distance in km beside the blip, 1 dot per pixel of the projected offset
                char km[16];
                snprintf(km, sizeof(km), "%.1fK", distance / 1000.0f);
                std::string label = contact->actor_name + " " + km;
                this->raws_debug_marks.push_back({{px, py}, label});
                this->raws_debug_lines.push_back(contact->actor_name + " " + std::to_string((int)distance) + "m ahead " +
                                                 std::to_string((int)ahead) + " right " + std::to_string((int)right) +
                                                 " -> px " + std::to_string(px - centre.x) + "," +
                                                 std::to_string(py - centre.y));
            }
        }
    }
    
}
void SCCockpit::drawShapeFaded(FrameBuffer *fb, RLEShape *shape, int first, int count, int row) {
    if (fb->width != 320 || fb->height != 200 || this->fade_tables.empty() || count <= 0) {
        fb->drawShape(shape);
        return;
    }
    // expand twice over different fills: a pixel the shape writes has the same value in both
    static std::vector<uint8_t> a, b;
    a.assign(320 * 200, 0);
    b.assign(320 * 200, 1);
    size_t used = 0;
    shape->Expand(a.data(), &used);
    shape->Expand(b.data(), &used);
    const size_t rows = this->fade_tables.size() / 256;
    for (int i = 0; i < 320 * 200; i++) {
        if (a[i] != b[i]) {
            continue;
        }
        int c = a[i];
        if (c >= first && c < first + count && (size_t) (row + c - first) < rows) {
            fb->framebuffer[i] = this->fade_tables[(size_t) (row + c - first) * 256 + fb->framebuffer[i]];
        } else {
            fb->framebuffer[i] = (uint8_t) c;
        }
    }
}
void SCCockpit::RenderRAWSDebug(FrameBuffer *fb, Point2D centre, int r_outer, int r_inner) {
    // debug overlay: the scope's outer (10 NM) and inner rings, a tick at half range, each contact's range in km
    fb->circle_slow(centre.x, centre.y, r_outer, 223);
    fb->circle_slow(centre.x, centre.y, r_inner, 223);
    int half = r_inner + (r_outer - r_inner) / 2;
    fb->plot_pixel(centre.x - half, centre.y, 223);
    fb->plot_pixel(centre.x + half, centre.y, 223);
    fb->plot_pixel(centre.x, centre.y - half, 223);
    fb->plot_pixel(centre.x, centre.y + half, 223);
    if (this->raws_symbol_sheet) {
        // every RAWS symbol with its index, 12 a row
        RSImageSet &symb = this->cockpit->MONI.INST.RAWS.SYMB;
        for (size_t i = 0; i < symb.GetNumImages(); i++) {
            int x = 4 + (int)(i % 12) * 26;
            int y = 4 + (int)(i / 12) * 22;
            for (int yy = y; yy < y + 20; yy++) {
                fb->line(x, yy, x + 24, yy, 0);
            }
            Point2D pos = {x + 12, y + 14};
            RLEShape *s = symb.GetShape(i);
            s->SetPosition(&pos);
            fb->drawShape(s);
            std::string n = std::to_string(i);
            Point2D tp = {x + 1, y + 1};
            fb->printText(this->big_font, &tp, (char *)n.c_str(), 223, 0, (uint32_t)n.size(), 1, 2);
        }
        return;
    }
    // the contacts as a list in the top left corner: offset from the scope centre in pixels, range in km
    int row = 0;
    for (auto &mark : this->raws_debug_marks) {
        std::string text = std::to_string(mark.first.x - centre.x) + "," + std::to_string(mark.first.y - centre.y) +
                           " " + mark.second;
        Point2D text_pos = {2, 2 + row * 7};
        fb->printText(this->big_font, &text_pos, (char *)text.c_str(), 223, 0, (uint32_t)text.size(), 1, 2);
        row++;
    }
}
void SCCockpit::RenderRAWS(Point2D pmfd_left = {84, 112}, FrameBuffer *fb = nullptr) {
    if (this->cockpit->MONI.INST.RAWS.NORM.data == nullptr) {
        return;
    }
    if (!fb) {
        fb = VGA.getFrameBuffer();
    }
    this->raws_debug_lines.clear();
    this->raws_debug_marks.clear();
    Point2D raws_size = {this->cockpit->MONI.INST.RAWS.NORM.GetWidth(), this->cockpit->MONI.INST.RAWS.NORM.GetHeight()};
    if (this->cockpit->MONI.INST.RAWS.x != 0 && this->cockpit->MONI.INST.RAWS.y != 0) {
        if (pmfd_left.x != 0 && pmfd_left.y != 0) {
            pmfd_left.x = this->cockpit->MONI.INST.RAWS.x;
            pmfd_left.y = this->cockpit->MONI.INST.RAWS.y;
        }
    }
    Point2D bottom_right = {pmfd_left.x + raws_size.x, pmfd_left.y + raws_size.y};
    this->cockpit->MONI.INST.RAWS.NORM.SetPosition(&pmfd_left);
    for (int y = pmfd_left.y; y < bottom_right.y; y++) {
        fb->line(pmfd_left.x, y, bottom_right.x, y, 0);
    }
    
    int heading = (int)this->heading;
    heading -= 360;
    heading += 90;
    heading = (heading + 360) % 360;
    float headingRad = heading / 180.0f * (float)M_PI;
    int rsize = this->cockpit->MONI.INST.RAWS.NORM.GetWidth() / 2;
    for (auto contact : this->current_mission->actors) {
        this->IdentifyRAWSContact(contact, fb, headingRad, pmfd_left, raws_size, false, rsize);
    }
    // drawn through the FADE table as GOG's RAWS draw method (2859:0729): the INFO pair's colour is see-through
    {
        const RAWSShape &rw = this->cockpit->MONI.INST.RAWS;
        this->drawShapeFaded(fb, &this->cockpit->MONI.INST.RAWS.NORM, rw.has_fade ? rw.fade_first : 0,
                             rw.has_fade ? 1 : 0, rw.fade_row);
    }
    if (this->raws_debug) {
        const RAWSShape &raws = this->cockpit->MONI.INST.RAWS;
        this->RenderRAWSDebug(fb, {pmfd_left.x + (raws.norm_cx - raws.x), pmfd_left.y + (raws.norm_cy - raws.y)},
                              raws.norm_r_outer, raws.norm_r_inner);
    }
}

void SCCockpit::RenderMFDSComm(Point2D pmfd_left, int mode, FrameBuffer *fb = nullptr) {
    if (this->cockpit->MONI.SHAP.data == nullptr) {
        return;
    }
    if (!fb) {
        fb = VGA.getFrameBuffer();
    }
    for (int i = 0; i < this->cockpit->MONI.SHAP.GetHeight(); i++) {
        fb->line(pmfd_left.x, pmfd_left.y + i, pmfd_left.x + this->cockpit->MONI.SHAP.GetWidth(), pmfd_left.y + i,
                 MFD_SCREEN_COLOUR);
    }
    Vector2D center = {this->player->position.x, this->player->position.y};
    Point2D pmfd_text = {pmfd_left.x + 20, pmfd_left.y + 20};
    Point2D pfmd_title = {pmfd_text.x + 12, pmfd_text.y};
    fb->printText(this->big_font, &pfmd_title, const_cast<char *>("Comm mode:"), 120, 0, 10, 1, 2);
    pfmd_title.y += 10;
    pfmd_title.x = pmfd_left.x + 20;
    fb->printText(this->big_font, &pfmd_title, const_cast<char *>("Select frequency"), 0, 0, 16, 1, 2);
    pmfd_text.y += 20;
    if (mode == 0) {
        int cpt = 1;
        for (auto ai : this->current_mission->friendlies) {
            Vector2D ai_position = {ai->object->position.x, ai->object->position.z};
            Vector2D roa_dir = {ai_position.x - center.x, ai_position.y - center.y};

            float distance = sqrtf((float)(roa_dir.x * roa_dir.x) + (float)(roa_dir.y * roa_dir.y));
            if (ai->actor_name != "PLAYER" && ai->is_active && ai->profile != nullptr) {
                std::string name_str = std::to_string(cpt) + ". " + ai->actor_name;
                Point2D pfmd_entry = {pmfd_text.x, pmfd_text.y};
                fb->printText(this->big_font, &pfmd_entry, (char *)name_str.c_str(), 120, 0,
                              (uint32_t)name_str.length(), 1, 2);
                pmfd_text.y += 10;
                cpt++;
            }
        }
        if (cpt == 1) {
            pfmd_title.y += 25;
            pfmd_title.x = pmfd_left.x + 32;
            fb->printText(this->big_font, &pfmd_title, const_cast<char *>("NO RECIVER"), 120, 0, 10, 1, 2);
        }
    } else if (mode > 0) {
        int cpt = 1;
        if (this->comm_actor != nullptr && this->comm_actor->profile != nullptr) {
            auto ai = this->comm_actor;
            int cpt_message = 1;
            for (auto asks : ai->profile->radi.opts) {
                if (!this->commOptionAvailable(ai, asks)) {
                    continue;
                }
                std::string toask = std::string("") + asks;
                std::string request = this->current_mission->player->profile->radi.asks.at(toask);
                Point2D pfmd_entry = {pmfd_text.x, pmfd_text.y};
                std::string asks_str = std::to_string(cpt_message) + ". " + request;
                fb->printText(this->big_font, &pfmd_entry, (char *)asks_str.c_str(), 124, 0,
                              (uint32_t)asks_str.length(), 1, 2);
                pmfd_text.y += 6;
                cpt_message++;
            }
        }
    }
    this->cockpit->MONI.SHAP.SetPosition(&pmfd_left);
    fb->drawShape(&this->cockpit->MONI.SHAP);
}

void SCCockpit::RenderMFDSDamage(Point2D pmfd_left, FrameBuffer *fb) {
    if (!fb) {
        fb = VGA.getFrameBuffer();
    }
    this->RenderMFDS(pmfd_left, fb);
    Point2D damage_pos = {pmfd_left.x +25, pmfd_left.y +15};
    RLEShape *damage_shape = this->cockpit->MONI.MFDS.DAMG.ARTS.GetShape(0);
    damage_shape->SetPosition(&damage_pos);
    fb->drawShape(damage_shape);
    for (auto sysm : subsystem_names) {
        auto& subsystem_id = sysm.second;
        for (auto& kv : subsystem_id) {
            const std::string &sub_system = kv.second;
            // GOG keeps one slot per system whatever its zone (applyGogSystemTable moves the F-16's ENGINE, RUDDER
            // and ELEVATOR to COCKPIT): look the system up by name in any zone
            int max_health = -1;
            int remaining = -1;
            for (auto &zone : this->player_plane->object->entity->sysm) {
                auto it = zone.second.find(sub_system);
                if (it == zone.second.end()) {
                    continue;
                }
                max_health = it->second;
                remaining = max_health;
                auto hz = this->player_plane->system_health.find(zone.first);
                if (hz != this->player_plane->system_health.end()) {
                    auto hs = hz->second.find(sub_system);
                    if (hs != hz->second.end()) {
                        remaining = hs->second;
                    }
                }
                break;
            }
            bool is_damaged = max_health >= 0 && remaining < max_health;
            if (is_damaged) {
                damage_shape = this->cockpit->MONI.MFDS.DAMG.ARTS.GetShape(sysm.first);
                damage_shape->SetPosition(&damage_pos);
                if (remaining != 0) {
                    damage_shape->SetColorReplacement(237);
                }
                fb->drawShape(damage_shape);
            }
        }
    }
    std::string fuel_status = "FUEL:";
    std::string fuel_amount = std::to_string(this->player_plane->fuel);
    Point2D fuel_pos = {pmfd_left.x + 70, pmfd_left.y + 30};
    fb->printText(this->big_font, &fuel_pos, (char *)fuel_status.c_str(), 0, 0, (uint32_t)fuel_status.length(), 1, 2);
    fuel_pos.x = pmfd_left.x + 70;
    fuel_pos.y += 6;
    fb->printText(this->big_font, &fuel_pos, (char *)fuel_amount.c_str(), 0, 0, (uint32_t)fuel_amount.length(), 1, 2);
}

/**
 * Render the cockpit in its current state.
 *
 * If the face number is non-negative, renders the cockpit in its 2D
 * representation using the VGA graphics mode. Otherwise, renders the
 * cockpit in its 3D representation using the OpenGL graphics mode.
 *
 * @param face The face number of the cockpit to render, or -1 to render
 * in 3D.
 */
void SCCockpit::Render(CockpitFace face) {
    this->face = face;
    FrameBuffer *fb{nullptr};
    bool upscale = false;
    bool wide_screen = false;
    VGA.activate();
    VGA.setPalette(&this->palette);
    upscale = VGA.upscale;
    wide_screen = VGA.wide_screen;
    VGA.upscale = false;
    VGA.wide_screen = false;
    static int frame_count = 0;
    fb = VGA.getFrameBuffer();
    fb->clear();
    if (debug_print) {
        debug_framebuffer->clear();
    }
    this->cannonAngularOffset = {0.0f, 0.0f};
    if (cockpit != nullptr) {
        if (this->face  == CockpitFace::CP_FRONT) {
            if (this->hud != nullptr) {
                this->hud_framebuffer->clear();
                this->RenderHUD({this->hud_framebuffer->width/2,this->hud_framebuffer->height/2}, this->hud_framebuffer);
                Point2D hud_pos = {
                    this->hud->small_hud->HINF->center_x - this->hud_framebuffer->width / 2,
                    this->hud->small_hud->HINF->center_y - this->hud_framebuffer->height / 2
                };
                fb->blit(this->hud_framebuffer->framebuffer, hud_pos.x, hud_pos.y , this->hud_framebuffer->width,
                            this->hud_framebuffer->height);
            }

        }
        if (this->face == CockpitFace::CP_BIG) {
            if (this->hud != nullptr) {
                this->hud_framebuffer->clear();
                this->RenderHUD({this->hud_framebuffer->width/2,this->hud_framebuffer->height/2}, this->hud_framebuffer);
                Point2D hud_pos = {
                    this->hud->large_hud->HINF->center_x - this->hud_framebuffer->width / 2,
                    this->hud->large_hud->HINF->center_y - this->hud_framebuffer->height / 2
                };
                fb->blit(this->hud_framebuffer->framebuffer, hud_pos.x, hud_pos.y , this->hud_framebuffer->width, this->hud_framebuffer->height);
            }
        }
        if (!this->hit_animation_playing) {
            fb->drawShape(this->cockpit->ARTP.GetShape(this->face));
        } else if (this->nbframes > 0) {
            nbframes--;
            FrameBuffer *hit_fb = new FrameBuffer(320,200);
            hit_fb->clear();
            hit_fb->drawShape(this->cockpit->ARTP.GetShape(this->face));
            cpt_y+=spd_y;
            cpt_x+=spd_x;
            fb->blit(hit_fb->framebuffer, cpt_x, cpt_y, hit_fb->width, hit_fb->height);
            delete hit_fb;
            if (cpt_x > 4) {
                spd_x = -spd_x;
            }
            if (cpt_x < -4) {
                spd_x = -spd_x;
            }
            if (cpt_y > 4) {
                spd_y = -spd_y;
            }
            if (cpt_y < -4) {
                spd_y = -spd_y;
            }   
            if (nbframes == 0) {
                this->hit_animation_playing = false;
            }
        }
        
        if (this->face  == CockpitFace::CP_FRONT || this->face  == CockpitFace::CP_BIG) {
            if (this->is_shooting && this->player_plane->weaps_load[this->player_plane->selected_weapon]->objct->wdat->weapon_id == ID_20MM) {
                RSImageSet *muzzle_flash_set = nullptr;
                if (this->face == CockpitFace::CP_FRONT) {
                    muzzle_flash_set = &this->cockpit->GUNF;
                } else if (this->face == CockpitFace::CP_BIG) {
                    muzzle_flash_set = &this->cockpit->GHUD;
                }
                if (muzzle_flash_set != nullptr) {
                    int muzzle_index = frame_count % muzzle_flash_set->GetNumImages();
                    static float acumulated_time = 0.0f;
                    float time_per_frame = 1.0f / 12.0f;

                    acumulated_time += GameTimer::getInstance().getDeltaTime();
                    if (acumulated_time >= time_per_frame) {
                        acumulated_time = 0.0f;
                        frame_count++;
                    }
                    RLEShape *muzzle_shape = muzzle_flash_set->GetShape(muzzle_index);
                    
                    fb->drawShape(muzzle_shape);
                }
                    
            }
            if (this->player_plane->weaps_load.size() > 0 && !this->player_plane->no_store &&
                this->player_plane->weaps_load[this->player_plane->selected_weapon] != nullptr) {
                if (this->radar_mode != RadarMode::ASST) {
                    switch (
                        this->player_plane->weaps_load[this->player_plane->selected_weapon]->objct->wdat->weapon_id) {
                    case ID_20MM:
                        this->radar_mode = RadarMode::AARD;
                        if (this->weapon_mode == Hud_weapon_mode::WM_HUD_STRAF) {
                            this->radar_mode = RadarMode::AGRD;
                        }
                        break;
                    case ID_AIM9J:
                    case ID_AIM9M:
                    case ID_AIM120:
                        this->radar_mode = RadarMode::AARD;
                        break;
                    case ID_MK20:
                    case ID_MK82:
                    case ID_DURANDAL:
                        this->radar_mode = RadarMode::AGRD;
                        break;
                    case ID_AGM65D:
                    case ID_GBU15:
                        this->radar_mode = RadarMode::AGRD;
                        break;
                    case ID_LAU3:
                        this->radar_mode = RadarMode::AGRD;
                        break;
                    }
                }
            }
            if (this->face ==CockpitFace::CP_FRONT) {
                this->RenderRAWS({84, 112}, fb);
                this->RenderAlti({161, 166}, fb);
                this->RenderSpeedOmetter({125, 166}, fb);
                this->RenderMasterWarning({0, 0}, fb);
            } else if (this->face == CockpitFace::CP_BIG) {
                this->RenderRAWSBig({84, 112}, fb);
                this->RenderMasterWarning({0, 0}, fb);
            }
            Point2D pmfd_right = {0, 200 - this->cockpit->MONI.SHAP.GetHeight()};
            Point2D pmfd_left = {320 - this->cockpit->MONI.SHAP.GetWidth() - 1,
                                    200 - this->cockpit->MONI.SHAP.GetHeight()};
            Point2D pmfd;
            bool mfds = false;
            if (this->show_radars) {
                if (!mfds) {
                    pmfd = pmfd_left;
                    mfds = true;
                } else {
                    pmfd = pmfd_right;
                }
                this->RenderMFDSRadar(pmfd, this->radarRange(), this->radar_mode);
            }
            if (this->show_weapons) {
                if (!mfds) {
                    pmfd = pmfd_left;
                    mfds = true;
                } else {
                    pmfd = pmfd_right;
                }
                this->RenderMFDSWeapon(pmfd);
            }
            if (this->show_comm) {
                if (!mfds) {
                    pmfd = pmfd_left;
                    mfds = true;
                } else {
                    pmfd = pmfd_right;
                }
                this->RenderMFDSComm(pmfd, this->comm_target);
            }
            if (this->show_damage) {
                if (!mfds) {
                    pmfd = pmfd_left;
                    mfds = true;
                } else {
                    pmfd = pmfd_right;
                }
                this->RenderMFDSDamage(pmfd, fb);
            }
            if (this->show_cam) {
                if (!mfds) {
                    pmfd = pmfd_left;
                    mfds = true;
                } else {
                    pmfd = pmfd_right;
                }
                this->RenderMFDSCamera(pmfd, fb);
            }
            this->RenderTargetInset(fb);
        }
        this->RenderCommMessages({0,200}, fb);
    }
    if (this->mouse_control) {
        Mouse.draw();
    }
    if (debug_print) {  
        VGA.getFrameBuffer()->blitWithMask(debug_framebuffer->framebuffer, 0, 0, debug_framebuffer->width, debug_framebuffer->height,255);
    }
    VGA.vSync();
    VGA.upscale = upscale;
    VGA.wide_screen = wide_screen;
}
void SCCockpit::Update() {
    this->yaw_speed = this->yaw - (this->player_plane->azimuthf / 10.0f);
    this->pitch_speed = this->pitch - (this->player_plane->elevationf / 10.0f);
    this->roll_speed = this->roll - (this->player_plane->twist / 10.0f);
    this->pitch = this->player_plane->elevationf / 10.0f;
    this->roll = this->player_plane->twist / 10.0f;
    this->yaw = this->player_plane->azimuthf / 10.0f;
    this->speed = (float)this->player_plane->airspeed;
    this->mach = this->player_plane->mach;
    this->g_limit = this->player_plane->Lmax;
    this->g_load = this->player_plane->g_load;
    this->throttle = this->player_plane->GetThrottle();
    this->altitude = this->player_plane->y;
    this->frames_in_flight++;
    this->heading = 360 - (this->player_plane->azimuthf / 10.0f);
    this->gear = this->player_plane->GetWheel();
    this->flaps = this->player_plane->GetFlaps() > 0;
    this->airbrake = this->player_plane->GetSpoilers() > 0;
    this->player = this->player_plane->object;
    // sub_1CE1D: the player's current order is an active waypoint only when it is a fly-to order (0xA5 waypoint,
    // 0xA6 area); otherwise (take off, land...) the original hides WAYP (loc_1A4D7) and parks the heading tape's
    // waypoint marker off its window (sub_193F4)
    {
        SCMissionWaypoint *wp = this->current_mission->waypoints[*this->nav_point_id];
        this->waypoint_active = wp->spot != nullptr && (wp->order == 0xA5 || wp->order == 0xA6);
    }
    this->weapoint_coords.x = this->current_mission->waypoints[*this->nav_point_id]->spot->position.x;
    this->weapoint_coords.y = this->current_mission->waypoints[*this->nav_point_id]->spot->position.z;

    Vector2D weapoint_direction = {this->weapoint_coords.x - this->player->position.x,
                                   this->weapoint_coords.y - this->player->position.z};
    float weapoint_azimut = (atan2f(weapoint_direction.y, weapoint_direction.x) * 180.0f / (float)M_PI);

    this->current_target = nullptr;
    
    if (this->target != nullptr) {
        switch (this->radar_mode) {
        case RadarMode::AFRD:
        case RadarMode::ASST:
        case RadarMode::AARD:
            if (this->target->entity->entity_type == EntityType::jet) {
                this->current_target = this->target;
            }
            break;
        case RadarMode::AGRD:
            if (this->target->entity->entity_type == EntityType::ground || this->target->entity->entity_type == EntityType::ornt || this->target->entity->entity_type == EntityType::swpn ||
                this->target->entity->entity_type == EntityType::ship || this->target->entity->entity_type == EntityType::carr || this->target->entity->entity_type == EntityType::lson) {
                this->current_target = this->target;
            }
            break;
        }
    }
    
    weapoint_azimut -= 360;
    weapoint_azimut += 90;
    if (weapoint_azimut > 360) {
        weapoint_azimut -= 360;
    }
    while (weapoint_azimut < 0) {
        weapoint_azimut += 360;
    }
    this->way_az = weapoint_azimut;
    Vector2D player_position = {this->player->position.x, this->player->position.z};
    float distance_to_waypoint = (this->weapoint_coords - player_position).Length();
    // height above the ground in whole feet (x 839/256, as the altitude): RALT and the ALTI ground marker
    this->radar_altitude_ft = (int) floorf((this->player_plane->y - this->player_plane->groundlevel) * 839.0f / 256.0f);
    std::ostringstream oss;
    
    
    
    std::string txt;
    int weapons_count = 0;
    if (this->player_plane->weaps_load.size() == 0) {
        txt = "NO WEAP";
    } else {
        if (this->player_plane->weaps_load[this->player_plane->selected_weapon] != nullptr) {
            int weapon_id = this->player_plane->weaps_load[this->player_plane->selected_weapon]->objct->wdat->weapon_id;
            for (auto weap : this->player_plane->weaps_load) {
                if (weap != nullptr && weap->objct->wdat->weapon_id == weapon_id) {
                    if (weap->objct->weaps.size() == 0) {
                        weapons_count += weap->nb_weap;
                    } else {
                        for (auto w : weap->objct->weaps) {
                            if (w != nullptr) {
                                weapons_count += w->nb_weap;
                            }
                        }
                    }
                    
                } 
            }
            if (this->current_target != nullptr) {
                RSEntity *weapon = this->player_plane->weaps_load[this->player_plane->selected_weapon]->objct;
                Vector3D dist_to_target = this->current_target->position - this->player_plane->object->position;
                this->target_in_range = dist_to_target.Length() <= (float) weapon->wdat->target_range;
            } else {
                this->target_in_range = false;
            }
            if (weapon_names.find(static_cast<weapon_ids>(weapon_id)) != weapon_names.end()) {
                txt = weapon_names[static_cast<weapon_ids>(weapon_id)];
            } else {
                txt = "UNKNOWN";
            }
            current_weapon_id = weapon_id;
        } else {
            txt = "NO WEAP";
        }
    }
    // NUMW / HUDM texts as STRIKE.EXE prints them (string pool at seg339 aDAim9m.. / aNav..): "%d AIM-9M" ..
    // "%d Vulcan"; delivery modes NAV (no store, mode 8), I-R (AGM-65D), CCIP, CCRP, E-O (GBU-15), STRF, SRM, MRM, DGFT
    static const std::unordered_map<int, std::string> hud_store_names = {
        {ID_AIM9M, "AIM-9M"}, {ID_AIM9J, "AIM-9J"}, {ID_AIM120, "AIM-120"}, {ID_AGM65D, "AGM-65D"},
        {ID_LAU3, "LAU3"},    {ID_MK20, "MK20"},    {ID_MK82, "MK82"},     {ID_DURANDAL, "Durandal"},
        {ID_GBU15, "GBU-15"}, {ID_20MM, "Vulcan"}};
    auto hud_name = hud_store_names.find(this->current_weapon_id);
    if (txt != "NO WEAP" && hud_name != hud_store_names.end()) {
        txt = hud_name->second;
    }
    // seg024:0150 (NUMW): the count is capped at 999 (the gun's 1000 rounds read "999 Vulcan")
    this->hud_text_tags["NUMW"] = std::to_string((std::min)(weapons_count, 999)) + " " + txt;
    std::string hudm = hud_weapon_mode_names[this->weapon_mode];
    if (this->player_plane->no_store) {
        // the store list's empty entry: "000 NONE" (seg339 string before aNone_0) and no delivery mode
        this->hud_text_tags["NUMW"] = "000 NONE";
        this->target_in_range = false;
    }
    if (this->player_plane->no_store) {
        hudm.clear();
    } else if (this->weapon_mode == Hud_weapon_mode::WM_HUD_IRST) {
        hudm = this->current_weapon_id == ID_GBU15 ? "E-O" : "I-R";
    } else if (this->weapon_mode == Hud_weapon_mode::WM_HUD_NONE) {
        hudm = "NAV";
    }
    this->hud_text_tags["HUDM"]=hudm;
    
    if (this->current_target != nullptr) {
        Vector3D dist_to_target = this->current_target->position - this->player_plane->position;
        float distance = dist_to_target.Length();

        oss.str("");
        oss << std::setw(3) << std::setfill('0') << std::fixed << std::setprecision(2) << distance / 1000.0f;
        this->hud_text_tags["TARG"]= "R "+oss.str();
        SCMissionActors *targetActor = nullptr;
        for (auto actor : this->current_mission->enemies) {
            if (actor->object == this->current_target && actor->is_active) {
                targetActor = actor;
                break;
            }
        }
        if (targetActor == nullptr) {
            for (auto actor : this->current_mission->friendlies) {
                if (actor->object == this->current_target && actor->is_active) {
                    targetActor = actor;
                    break;
                }
            }
        }
        if (targetActor != nullptr && targetActor->is_destroyed) {
            targetActor = nullptr;
            this->target = nullptr;
            this->current_target = nullptr;
        }
        this->current_target_actor = targetActor;
        float target_velocity = targetActor != nullptr ? targetActor->plane != nullptr ? targetActor->plane->airspeed : 0.0f : 0.0f;
        oss.str("");
        oss << std::setw(3) << std::setfill('0') << std::fixed << std::setprecision(2) << target_velocity;
        this->hud_text_tags["CLSR"]= "C "+oss.str();
        if (this->target_in_range) {
            this->hud_text_tags["IRNG"]= "IN RNG";
        } else {
            this->hud_text_tags["IRNG"]= "";
        }
    } else {
        this->hud_text_tags["TARG"] = "";
        this->hud_text_tags["CLSR"]="";
        this->hud_text_tags["IRNG"]= "";
        
    }
    oss.str("");
    oss << std::setw(2) << std::fixed << std::setprecision(1) << this->g_load;
    this->hud_text_tags["GFRC"]= oss.str()+"G";
    oss.str("");
    oss << std::setw(2) << std::fixed << std::setprecision(1) << (float)this->player_plane->object->entity->jdyn->max_g;
    this->hud_text_tags["MAXG"]= oss.str()+"G";
    oss.str("");
    oss << std::setw(3) << std::fixed << std::setprecision(2) << this->mach;
    std::string speed_buffer = oss.str();
    this->hud_text_tags["MACH"]= oss.str()+"M";
    oss.str("");
    oss.clear();
    oss << std::setw(4) << std::setfill('0') << std::fixed << std::setprecision(1) << distance_to_waypoint / 1000.0f;
    this->hud_text_tags["WAYP"]= this->waypoint_active ? "D"+oss.str() : "";
    oss.str("");
    oss.clear();
    // RALT (loc_1A698): "A%02ld,%ld", thousands and hundreds of feet above the ground
    {
        char ralt[16];
        int ft = this->radar_altitude_ft < 0 ? 0 : this->radar_altitude_ft;
        snprintf(ralt, sizeof(ralt), "A%02d,%d", ft / 1000, (ft % 1000) / 100);
        this->hud_text_tags["RALT"] = ralt;
    }

    this->hud_text_tags["LNDG"]= this->player_plane->GetWheel() > 0 ? "GEAR" : "";
    this->hud_text_tags["FLAP"]= this->player_plane->GetFlaps() > 0 ? "FLAP" : "";
    this->hud_text_tags["SPDB"]= this->player_plane->GetSpoilers() > 0 ? "BREAK" : "";
    // THRO (loc_1A719): the throttle notch 0..10 (engine +1Eh, set by the throttle keys) from the table at ds:0BD8,
    // "MIL 0".."MIL 5" then "AFT 1".."AFT 5"; the remake keeps the notch as throttle / 10
    {
        int notch = (std::clamp)(this->player_plane->GetThrottle() / 10, 0, 10);
        this->hud_text_tags["THRO"] = notch <= 5 ? "MIL " + std::to_string(notch) : "AFT " + std::to_string(notch - 5);
    }
    // CALA update (loc_1A796): "C" for calibrated airspeed, "T" for true
    this->hud_text_tags["CALA"]= SCGameOptions::get(SCGameOptions::CALIBRATED_AIRSPEED) ? "C" : "T";
    // the HUD projects from the same eye the 3D view is drawn from (the original's view object, sub_15155)
    Vector3D camera_position = this->player->position + this->eyeOffset(this->face == CockpitFace::CP_BIG ? 4 : 0);
    this->cockpit_camera.SetPosition(&camera_position);
    this->cockpit_camera.resetRotate();
    this->cockpit_camera.rotate(
        -tenthOfDegreeToRad(this->player_plane->elevationf),
        -tenthOfDegreeToRad(this->player_plane->azimuthf),
        -tenthOfDegreeToRad(this->player_plane->twist)
    );
    // the HUD projects with the view's own FOV and centre, as the 3D picture under it is drawn
    this->viewProjection(this->face == CockpitFace::CP_BIG ? 4 : 0, this->cockpit_camera.fovy, this->hud_offset_x,
                         this->hud_offset_y);
    this->cockpit_camera.update();

}
void SCCockpit::RenderHUD() {
    FrameBuffer *hud = this->hud_framebuffer;
    if (hud == nullptr) {
        return;
    }
    hud->fillWithColor(255);
    Point2D hud_center = {hud->width / 2, hud->height / 2};
    this->RenderHUD(hud_center, hud);
    
}

void SCCockpit::RenderAlti(Point2D pmfd_left = {177, 179}, FrameBuffer *fb = nullptr) {
    if (!fb) {
        fb = VGA.getFrameBuffer();
    }
    if (this->cockpit->MONI.INST.ALTI.ARTS.GetNumImages() == 0) {
        return;
    }
    if (this->cockpit->MONI.INST.ALTI.x != 0 && this->cockpit->MONI.INST.ALTI.y != 0) {
        if (pmfd_left.x != 0 && pmfd_left.y != 0) {
            pmfd_left.x = this->cockpit->MONI.INST.ALTI.x;
            pmfd_left.y = this->cockpit->MONI.INST.ALTI.y;
        }
    }
    RLEShape *shape = this->cockpit->MONI.INST.ALTI.ARTS.GetShape(0);
    Point2D raws_size = {shape->GetWidth(), shape->GetHeight()};
    Point2D bottom_right = {pmfd_left.x + raws_size.x, pmfd_left.y + raws_size.y};
    shape->SetPosition(&pmfd_left);
    fb->drawShape(shape);
    // loc_17432 / loc_174CA (GOG 10551/105E9): whole feet = altitude * 839/256 (floored), one needle of radius 8 in
    // colour 29 from the INFO centre, a full turn per 1000 ft, 0 at 6 o'clock and counter-clockwise on screen (the
    // line routine sub_17242: x = cx + 8 sin a (sub_54876 -> sub_58063), y = cy + 8 cos a (sub_5483F -> sub_580A7))
    Point2D center = {pmfd_left.x + raws_size.x / 2, pmfd_left.y + raws_size.y / 2};
    const InfoShape &info = this->cockpit->MONI.INST.ALTI;
    if (info.center_x != 0 || info.center_y != 0) {
        center = {pmfd_left.x + info.center_x - info.x, pmfd_left.y + info.center_y - info.y};
    }
    int feet = (int) floorf(this->altitude * 839.0f / 256.0f);
    int in_thousand = ((feet % 1000) + 1000) % 1000;
    float a = degreeToRad((float) ((in_thousand * 256 / 100 * 36) >> 8));
    fb->line(center.x, center.y, center.x + (int) floorf(8.0f * sinf(a)), center.y + (int) floorf(8.0f * cosf(a)), 29);
}
void SCCockpit::RenderSpeedOmetter(Point2D pmfd_left = {125, 166}, FrameBuffer *fb = nullptr) {
    if (!fb) {
        fb = VGA.getFrameBuffer();
    }
    if (this->cockpit->MONI.INST.AIRS.ARTS.GetNumImages() == 0) {
        return;
    }
    if (this->cockpit->MONI.INST.AIRS.x != 0 && this->cockpit->MONI.INST.AIRS.y != 0) {
        if (pmfd_left.x != 0 && pmfd_left.y != 0) {
            pmfd_left.x = this->cockpit->MONI.INST.AIRS.x;
            pmfd_left.y = this->cockpit->MONI.INST.AIRS.y;
        }
    }
    RLEShape *shape = this->cockpit->MONI.INST.AIRS.ARTS.GetShape(0);
    Point2D raws_size = {shape->GetWidth(), shape->GetHeight()};
    Point2D bottom_right = {pmfd_left.x + raws_size.x, pmfd_left.y + raws_size.y};
    shape->SetPosition(&pmfd_left);
    fb->drawShape(shape);
    // loc_174EE / loc_17598 (GOG 1060D/106B7): knots * 36/85 degrees (850 kt a turn), at most 359, 0 at 6 o'clock
    // and counter-clockwise on screen, as the altimeter; sub_172F3 draws no needle but a tick on the rim, radius 6
    // to 8, in colour 233
    Point2D center = {pmfd_left.x + raws_size.x / 2, pmfd_left.y + raws_size.y / 2};
    const InfoShape &info = this->cockpit->MONI.INST.AIRS;
    if (info.center_x != 0 || info.center_y != 0) {
        center = {pmfd_left.x + info.center_x - info.x, pmfd_left.y + info.center_y - info.y};
    }
    int deg = (std::min)((int) (this->speed * 36.0f / 85.0f), 359);
    float a = degreeToRad((float) (std::max)(deg, 0));
    fb->line(center.x + (int) floorf(6.0f * sinf(a)), center.y + (int) floorf(6.0f * cosf(a)),
             center.x + (int) floorf(8.0f * sinf(a)), center.y + (int) floorf(8.0f * cosf(a)), 233);
}

void SCCockpit::RenderMasterWarning(Point2D master_warning_pos, FrameBuffer *fb) {
    if (!fb) {
        fb = VGA.getFrameBuffer();
    }
    if (this->cockpit->MONI.INST.MWRN.ARTS.GetNumImages() == 0) {
        return;
    }
    RLEShape *shape{nullptr};
    int ir_warning = 0;
    int rd_warning = 0;
    switch (this->face) {
    case CockpitFace::CP_FRONT:
        master_warning_pos.x = this->cockpit->MONI.INST.MWRN.x;
        master_warning_pos.y = this->cockpit->MONI.INST.MWRN.y;
        shape = this->cockpit->MONI.INST.MWRN.ARTS.GetShape(3);
        ir_warning = 4;
        rd_warning = 5;
        break;
    case CockpitFace::CP_BIG:
        shape = this->cockpit->MONI.INST.MWRN.ARTS.GetShape(0);
        master_warning_pos.x = this->cockpit->MONI.INST.MWRN.zoom_x - shape->GetWidth()+1;
        master_warning_pos.y = this->cockpit->MONI.INST.MWRN.zoom_y - shape->GetHeight()+1;
        ir_warning = 1;
        rd_warning = 2;
        break;
    default:
        return;
    }
    
    shape->SetPosition(&master_warning_pos);
    fb->drawShape(shape);
    if (this->current_mission->player->weapon_shooted_at_me != nullptr) {
        if (this->current_mission->player->weapon_shooted_at_me->target == this->current_mission->player) {
            static int flash_timer = 0;
            flash_timer++;
            if (flash_timer % 20 < 10) {
                RSEntity *weapon_entity = this->current_mission->player->weapon_shooted_at_me->obj;
                int warning_type = 0;
                if (weapon_entity != nullptr && weapon_entity->wdat != nullptr) {
                    switch (weapon_entity->wdat->weapon_id) {
                    case ID_AIM9J:
                    case ID_AIM9M:
                    case ID_SA2:
                        warning_type = ir_warning;
                        break;
                    case ID_SA6:
                    case ID_AIM120:
                        ir_warning = rd_warning;
                        break; 
                    }
                }
                RLEShape *flash_shape = this->cockpit->MONI.INST.MWRN.ARTS.GetShape(ir_warning);
                flash_shape->SetPosition(&master_warning_pos);
                fb->drawShape(flash_shape);
            }
        }
    }
}

int SCCockpit::airRadarMaxNm() {
    const std::vector<uint8_t> &info = this->cockpit->MONI.MFDS.AARD.INFO;
    if (info.size() >= 9) {
        int nm = (int16_t) (info[7] | (info[8] << 8));
        if (nm > 0) {
            return nm;
        }
    }
    return 80;
}

// AGRD INFO: bytes 6, 7, 3, word scan period, byte, byte colour, dword max range, dword min range (8.8 metres)
float SCCockpit::gndRadarMax() {
    const std::vector<uint8_t> &info = this->cockpit->MONI.MFDS.AGRD.INFO;
    if (info.size() >= 15) {
        int32_t v = (int32_t) (info[7] | (info[8] << 8) | (info[9] << 16) | ((uint32_t) info[10] << 24));
        if (v > 0) {
            return (float) v / 256.0f;
        }
    }
    return 18250.0f;
}

float SCCockpit::gndRadarMin() {
    const std::vector<uint8_t> &info = this->cockpit->MONI.MFDS.AGRD.INFO;
    if (info.size() >= 15) {
        int32_t v = (int32_t) (info[11] | (info[12] << 8) | (info[13] << 16) | ((uint32_t) info[14] << 24));
        if (v > 0) {
            return (float) v / 256.0f;
        }
    }
    return 578.75f;
}

float SCCockpit::radarRange() {
    if (this->air_range_nm <= 0) {
        this->air_range_nm = this->airRadarMaxNm();
    }
    if (this->gnd_range <= 0.0f) {
        this->gnd_range = this->gndRadarMax();
        this->gnd_zoom = 1;
    }
    if (this->radar_mode == RadarMode::AGRD) {
        return this->gnd_range;
    }
    return (float) this->air_range_nm * 1852.0f * (this->air_range_doubled ? 2.0f : 1.0f);
}

// '[' halves the range, ']' doubles it; past either end the range wraps to the other end.
void SCCockpit::radarRangeStep(bool halve) {
    // loc_1D018 / loc_1D026: the range keys do nothing in single-target track (+1Bh == 1)
    if (this->radar_mode == RadarMode::ASST) {
        return;
    }
    this->radarRange();
    if (this->radar_mode == RadarMode::AGRD) {
        if (halve) {
            this->gnd_range /= 2.0f;
            this->gnd_zoom *= 2;
            if (this->gnd_zoom > 32) {
                this->gnd_range = this->gndRadarMax();
                this->gnd_zoom = 1;
            }
        } else {
            this->gnd_range *= 2.0f;
            this->gnd_zoom /= 2;
            if (this->gnd_zoom < 1) {
                this->gnd_range = this->gndRadarMin();
                this->gnd_zoom = 32;
            }
        }
        return;
    }
    int max_nm = this->airRadarMaxNm();
    this->air_range_doubled = false;
    if (halve) {
        this->air_range_nm /= 2;
        if (this->air_range_nm < max_nm / 8) {
            this->air_range_nm = max_nm;
        }
    } else {
        this->air_range_nm *= 2;
        if (this->air_range_nm > max_nm) {
            this->air_range_nm = max_nm / 8;
        }
    }
}

int SCCockpit::radarHalfAngle() {
    const std::vector<uint8_t> &info = this->cockpit->MONI.MFDS.AARD.INFO;
    if (info.size() >= 11) {
        int width = (int16_t) (info[9] | (info[10] << 8));
        if (width > 0) {
            return width / 2;
        }
    }
    return 60;
}

bool SCCockpit::RenderCommMessages(Point2D pmfd_text, FrameBuffer *fb) {
    bool hasMessage = false;
    if (fb == nullptr) {
        fb = VGA.getFrameBuffer();
    }
    // The queue, its timing and the delivery are the mission's (SCMission::updateRadio, which the Alt+P pause loop
    // does not run, as sub_1EA36): here the message on show and the cockpit text (word_72A94, its own slot) are drawn.
    // Delivery stops with RADIO damaged (loc_1F328); cockpit text still shows.
    SCMission *m = this->current_mission;
    std::vector<std::string> lines;
    if (m->radio_on_show != nullptr) {
        // SPEECH off (byte_7236D = 0): the message is shown but its voice is not played (sub_5AAB2)
        if (!m->radio_on_show->voiced) {
            m->radio_on_show->voiced = true;
            if (m->radio_on_show->sound != nullptr && SCGameOptions::get(SCGameOptions::SPEECH)) {
                Mixer.playSoundVoc(m->radio_on_show->sound->data, m->radio_on_show->sound->size);
            }
        }
        lines.push_back(m->radio_on_show->message);
    }
    if (m->cockpit_text_active) {
        lines.push_back(m->cockpit_text);
    }
    RLEShape *background_message = this->cockpit->PLAQ.shapes.GetShape(2);
    RSFont *fnt = this->cockpit->PLAQ.fonts[1].font;
    int y = pmfd_text.y;
    for (auto &line : lines) {
        int top = y - background_message->GetHeight() - 1;
        if (top < 0) {
            break;
        }
        hasMessage = true;
        Point2D b_message_pos = {pmfd_text.x, top};
        background_message->SetPosition(&b_message_pos);
        Point2D radio_text = {4, b_message_pos.y + 3};
        fb->drawShape(background_message);
        std::string text = line;
        std::transform(text.begin(), text.end(), text.begin(), ::toupper);
        fb->printText(fnt, &radio_text, (char *) text.c_str(), 0, 0, (uint32_t) text.size(), 1, 2);
        y = top;
    }
    return hasMessage;
}

// sub_4FBF1 (Alt+P) draws "game paused" once with sub_1450B, the radio message bar routine, before its key loop:
// arg_E = 0 takes the bar's first font (the radio messages take the second), arg_C = 1 centres the bar and the text
// across the view (x = (width - text width) / 2), and the y is word_72B30, which is never written: 0, the top of the
// view. The text sits in the middle of the bar's height.
void SCCockpit::RenderPauseBox(FrameBuffer *fb) {
    if (fb == nullptr) {
        fb = VGA.getFrameBuffer();
    }
    if (this->cockpit == nullptr || this->cockpit->PLAQ.fonts.empty()) {
        return;
    }
    RLEShape *bar = this->cockpit->PLAQ.shapes.GetShape(2);
    RSFont *fnt = this->cockpit->PLAQ.fonts[0].font;
    if (bar == nullptr || fnt == nullptr) {
        return;
    }
    const char *text = "game paused";
    Point2D bar_pos = {(320 - bar->GetWidth()) / 2, 0};
    bar->SetPosition(&bar_pos);
    fb->drawShape(bar);
    RLEShape *probe = fnt->GetShapeForChar('A');
    int font_h = probe != nullptr ? probe->GetHeight() : 5;
    Point2D text_pos = {0, (bar->GetHeight() - font_h) / 2 - 1};
    fb->printText(fnt, &text_pos, (char *)text, 0, 0, (uint32_t)strlen(text), 1, 2, TEXT_JUSTIFY_CENTER, 320);
}

// sub_14795: in the outside views the cockpit text (word_72A94: "Chase Plane", "Flaps OFF"...) is a plaque centred
// across the bottom of the view, on PLAQ shape 0 (96x13). STRIKE.EXE's own screenshots (MISN-1A, F2 then F) show
// it at x 112..207, y 177..189, the text centred on it. Its bold face is not one of the PLAQ fonts as the engine
// loads them (font 0 is too wide for the plate), so the second, smaller one is used.
void SCCockpit::RenderViewLabel(FrameBuffer *fb, const std::string &label) {
    if (fb == nullptr || label.empty() || this->cockpit == nullptr || this->cockpit->PLAQ.fonts.empty()) {
        return;
    }
    RLEShape *plate = this->cockpit->PLAQ.shapes.GetShape(0);
    RSFont *fnt = this->cockpit->PLAQ.fonts.size() > 1 ? this->cockpit->PLAQ.fonts[1].font : this->cockpit->PLAQ.fonts[0].font;
    if (plate == nullptr || fnt == nullptr) {
        return;
    }
    Point2D plate_pos = {(320 - plate->GetWidth()) / 2, 177};
    plate->SetPosition(&plate_pos);
    fb->drawShape(plate);
    RLEShape *probe = fnt->GetShapeForChar('A');
    int font_h = probe != nullptr ? probe->GetHeight() : 5;
    std::string text = label;
    std::transform(text.begin(), text.end(), text.begin(), ::toupper);
    Point2D text_pos = {0, plate_pos.y + (plate->GetHeight() - font_h) / 2 - 1};
    fb->printText(fnt, &text_pos, (char *) text.c_str(), 0, 0, (uint32_t) text.size(), 1, 2, TEXT_JUSTIFY_CENTER, 320);
}

// Remake extra, not in STRIKE.EXE: a box in the top-right corner with a wireframe outline of the selected target (its
// lowest-detail LOD, orthographic, turned as the target is relative to the player's aircraft) and the target's name.
void SCCockpit::RenderTargetInset(FrameBuffer *fb) {
    if (fb == nullptr || this->current_target == nullptr || this->player_plane == nullptr) {
        return;
    }
    RSEntity *ent = this->current_target->entity;
    const int bw = 70, bh = 56;
    const int bx1 = 320 - bw - 2, by1 = 2, bx2 = bx1 + bw, by2 = by1 + bh;
    const uint8_t colour = 223;
    fb->line(bx1, by1, bx2, by1, colour);
    fb->line(bx2, by1, bx2, by2, colour);
    fb->line(bx2, by2, bx1, by2, colour);
    fb->line(bx1, by2, bx1, by1, colour);

    std::string name = this->current_target->member_name;
    for (char &c : name) {
        c = (char) toupper((unsigned char) c);
    }
    const int text_h = 8;
    if (this->font != nullptr && !name.empty()) {
        Point2D tp = {bx1 + 3, by2 - text_h};
        fb->printText(this->font, &tp, (char *) name.c_str(), 0, 0, (uint32_t) name.size(), 1, 2);
    }
    if (ent == nullptr || ent->vertices.empty() || ent->triangles.empty()) {
        return;
    }

    // target basis in world (engine model vertices: x nose, y up, z = -right)
    Vector3D t_nose, t_up, t_right;
    if (this->current_target_actor != nullptr && this->current_target_actor->plane != nullptr) {
        SCPlane *tp = this->current_target_actor->plane;
        t_right = {tp->ptw.v[0][0], tp->ptw.v[0][1], tp->ptw.v[0][2]};
        t_up = tp->upAxis();
        t_nose = tp->forward;
    } else {
        float psi = degreeToRad(-(float) this->current_target->azymuth);
        t_nose = {-sinf(psi), 0.0f, -cosf(psi)};
        t_up = {0.0f, 1.0f, 0.0f};
        t_right = {cosf(psi), 0.0f, -sinf(psi)};
    }
    Vector3D p_right = {this->player_plane->ptw.v[0][0], this->player_plane->ptw.v[0][1], this->player_plane->ptw.v[0][2]};
    Vector3D p_up = this->player_plane->upAxis();

    // lowest-detail LOD with triangles, else every triangle
    std::vector<uint16_t> tris;
    for (auto it = ent->lods.rbegin(); it != ent->lods.rend() && tris.empty(); ++it) {
        for (int i = 0; i < it->numTriangles; i++) {
            tris.push_back(it->triangleIDs[i]);
        }
    }
    if (tris.empty()) {
        for (size_t i = 0; i < ent->triangles.size(); i++) {
            tris.push_back((uint16_t) i);
        }
    }
    std::vector<Point2Df> proj(ent->vertices.size(), Point2Df{0.0f, 0.0f});
    float extent = 0.001f;
    for (size_t i = 0; i < ent->vertices.size(); i++) {
        const Point3D &v = ent->vertices[i];
        Vector3D w = t_nose * v.x + t_up * v.y - t_right * v.z;
        proj[i] = {w.DotProduct(&p_right), w.DotProduct(&p_up)};
        extent = (std::max)(extent, (std::max)(fabsf(proj[i].x), fabsf(proj[i].y)));
    }
    const int cx = (bx1 + bx2) / 2, cy = (by1 + by2 - text_h) / 2;
    const float scale = ((bh - text_h) / 2 - 3) / extent;
    for (uint16_t id : tris) {
        if (id >= ent->triangles.size()) {
            continue;
        }
        const Triangle &tr = ent->triangles[id];
        for (int e = 0; e < 3; e++) {
            uint16_t a = tr.ids[e], b = tr.ids[(e + 1) % 3];
            if (a >= proj.size() || b >= proj.size()) {
                continue;
            }
            fb->lineWithBox(cx + (int) (proj[a].x * scale), cy - (int) (proj[a].y * scale), cx + (int) (proj[b].x * scale),
                            cy - (int) (proj[b].y * scale), colour, bx1 + 1, bx2, by1 + 1, by2 - text_h);
        }
    }
}

void SCCockpit::RenderMFDSCamera(Point2D pmfd_left, FrameBuffer *fb) {
    SCRenderer &renderer = SCRenderer::getInstance();
    
    if (!fb) {
        fb = VGA.getFrameBuffer();
    }


    // Récupérer les dimensions de la texture
    int texWidth  = 107;
    int texHeight = 75;

    int mdfs_height = this->cockpit->MONI.SHAP.GetHeight()-20;
    int mdfs_width = this->cockpit->MONI.SHAP.GetWidth()-8;
    if (texWidth <= 0 || texHeight <= 0) {
        return;
    }

    // Lire les pixels RGBA depuis la texture OpenGL
    std::vector<uint8_t> rgbaPixels(texWidth * texHeight * 4);
    
    glBindTexture(GL_TEXTURE_2D, renderer.texture);
    glGetTexImage(GL_TEXTURE_2D, 0, GL_RGBA, GL_UNSIGNED_BYTE, rgbaPixels.data());
    glBindTexture(GL_TEXTURE_2D, 0);


    // Construire la LUT si la palette a changé
    if (this->palette_lut_dirty) {
        this->BuildPaletteLUT();
    }

    // Convertir le buffer RGBA redimensionné en buffer indexé palette 8 bits via LUT
    std::vector<uint8_t> indexedBuffer(mdfs_width * mdfs_height);
    int buffer_size = (mdfs_width * mdfs_height)-1;
    for (int i = 0; i < mdfs_width * mdfs_height; i++) {
        uint8_t r = rgbaPixels[i * 4 + 0];
        uint8_t g = rgbaPixels[i * 4 + 1];
        uint8_t b = rgbaPixels[i * 4 + 2];

        // Quantifier sur 5 bits et former la clé
        uint32_t key = (((uint32_t)r >> 3) << 10) | (((uint32_t)g >> 3) << 5) | ((uint32_t)b >> 3);
        indexedBuffer[buffer_size-i] = this->palette_lut[key];
    }

    // Blitter le buffer indexé dans le FrameBuffer à la position pmfd_left
    int decalage_x = 8;
    fb->blit(indexedBuffer.data(), pmfd_left.x+decalage_x, pmfd_left.y+11, mdfs_width, mdfs_height);
    this->cockpit->MONI.SHAP.SetPosition(&pmfd_left);
    fb->drawShape(&this->cockpit->MONI.SHAP);
    Point2D center = {pmfd_left.x + mdfs_width / 2, pmfd_left.y + mdfs_height / 2};
    this->cockpit->MONI.MFDS.GCAM.ARTS.GetShape(0)->SetPosition(&center);
    fb->drawShape(this->cockpit->MONI.MFDS.GCAM.ARTS.GetShape(0));
}
void SCCockpit::BuildPaletteLUT() {
    VGAPalette &pal = this->palette;
    this->palette_lut.clear();
    // Précalcule pour chaque combinaison r,g,b réduite (5 bits par composante = 32768 entrées)
    for (int r = 0; r < 256; r += 8) {
        for (int g = 0; g < 256; g += 8) {
            for (int b = 0; b < 256; b += 8) {
                int bestIndex = 128; // Index de départ dans la plage verte
                int bestDist  = INT_MAX;

                // Convertir RGB en luminosité
                float luminance = 0.299f * r + 0.587f * g + 0.114f * b;

                // Chercher uniquement dans la plage [128-159] (dégradé de vert)
                for (int c = 128; c <= 159; c++) {
                    int dr = r - (int)pal.colors[c].r;
                    int dg = g - (int)pal.colors[c].g;
                    int db = b - (int)pal.colors[c].b;
                    int dist = dr * dr + dg * dg + db * db;
                    if (dist < bestDist) {
                        bestDist  = dist;
                        bestIndex = c;
                        if (dist == 0) break;
                    }
                }
                // Clé = r5g5b5 packed sur 15 bits
                uint32_t key = ((r >> 3) << 10) | ((g >> 3) << 5) | (b >> 3);
                this->palette_lut[key] = (uint8_t)bestIndex;
            }
        }
    }
    this->palette_lut_dirty = false;
}
void SCCockpit::SetCommActorTarget(int target) {
    if (target == 0) {
        this->comm_actor = nullptr;
    } else {
        int cpt = 1;
        for (auto ai : this->current_mission->friendlies) {
            if (ai->actor_name != "PLAYER" && ai->is_active) {
                if (cpt == target) {
                    this->comm_actor = ai;
                    this->comm_target = cpt;
                    break;
                }
                cpt++;
            }
        }
    }
}
// numéro de message de respondToRadioMessage pour la ligne choisie du menu: the menu lists only the available
// options, so line N is the N-th available one; respondToRadioMessage counts over every option
int SCCockpit::CommMessageId(int line) {
    if (this->comm_actor == nullptr || this->comm_actor->profile == nullptr) {
        return line;
    }
    int listed = 0;
    int index = 0;
    for (char opt : this->comm_actor->profile->radi.opts) {
        index++;
        if (this->commOptionAvailable(this->comm_actor, opt)) {
            listed++;
            if (listed == line) {
                return index;
            }
        }
    }
    return 0;
}

// seg016:0x2AC. [bp-5] = (player flight object +20h == 0), the player in the air (+20h set on the ground). The
// letters are the player's RADI ASKS:
//   e request takeoff: on the ground
//   f request landing: in the air and within 5000 of the called actor
//   g break formation: byte_6E4D4 && !byte_6E4D5 (the wingman holds its slot)
//   h build formation: !(byte_6E4CD || (D4 && !D5)) (not in formation, no enemy aircraft up)
//   i attack target: the player has a target (player +5Ah -> +0Dh)
//   j return to base: !D5
//   k help me!: !(D4 && !D5) && byte_6E4CD
//   l maintain silence: !byte_6E4D6; m break silence: byte_6E4D6
//   anything else (d request status): always
bool SCCockpit::commOptionAvailable(SCMissionActors *actor, char opt) {
    SCMission *m = this->current_mission;
    bool holding = m->wing_in_formation && !m->wing_state2;
    switch (opt) {
    case 'e':
        return this->player_plane != nullptr && this->player_plane->on_ground;
    case 'f': {
        if (this->player_plane == nullptr || this->player_plane->on_ground || actor == nullptr ||
            actor->object == nullptr) {
            return false;
        }
        Vector3D own = {this->player_plane->x, this->player_plane->y, this->player_plane->z};
        return (actor->object->position - own).Length() < 5000.0f;
    }
    case 'g':
        return holding;
    case 'h':
        return !(m->enemy_air_up || holding);
    case 'i':
        return this->target != nullptr;
    case 'j':
        return !m->wing_state2;
    case 'k':
        return !holding && m->enemy_air_up;
    case 'l':
        return !m->wing_silent;
    case 'm':
        return m->wing_silent;
    default:
        return true;
    }
}
void SCCockpit::printTTAG(Point2D pos, HUD_POS &tag, std::string name, FrameBuffer *fb, RSFont *font) {
    // TTAG (sub_88CAD): the position is the chunk's 2nd and 3rd shorts, the latter less one
    Point2D tag_pos = {pos.x + tag.x, pos.y + tag.y - 1};
    if (tag.z == 0) {
        return;
    }
    std::string value = this->hud_text_tags[name];
    fb->printText(font, &tag_pos, (char *)value.c_str(), 0, 0, (uint32_t)value.size(), 1, 2);
}
void SCCockpit::RenderMissileHud(Point2D position, FrameBuffer *fb, CHUD *hud, Point2D hudTopLeft, Point2D hudBottomRight, Point2D hudCenter) {
    if (!fb) {
        fb = VGA.getFrameBuffer();
    }
    static float msd_x = position.x;
    static float msd_y = position.y;
    int circle_size = hud->CIRC->radius;
    fb->circle_slow(position.x, position.y, circle_size, 223);
    static float x_sign = 0.5f;
    static float y_sign = 0.1f;
    // WeaponSystem_FrameUpdate_3F8C0 : point d'emport accroche (+0x0B) quand WeaponStation_TestTargetLock rend la cible suivie
    bool locked = false;
    if (this->current_target != nullptr && this->current_target_actor != nullptr) {
        SCWeaponLoadoutHardPoint *station = this->player_plane->weaps_load[this->player_plane->selected_weapon];
        if (station != nullptr) {
            locked = this->player_plane->seekerLocks(station->objct, this->current_target_actor);
        }
    }
    if (!locked) {
        msd_x += x_sign;
        if (x_sign == 0.5f && msd_x > circle_size+position.x) {
            x_sign = -0.5f;
        } else if (x_sign == -0.5f && msd_x < (position.x-circle_size)) {
            x_sign = 0.5f;
        }
        if (y_sign == 0.1f && msd_y > circle_size+position.y) {
            y_sign = -0.1f;
        } else if (y_sign == -0.1f && msd_y < (position.y-circle_size)) {
            y_sign = 0.1f;
        }
        msd_y += y_sign;
        Point2D msd_pos = {(int)msd_x, (int)msd_y};
        hud->MISD->SHAP->SetPosition(&msd_pos);
        fb->drawShape(hud->MISD->SHAP);
    }
    if (this->current_target != nullptr) {
        int target_screen_x, target_screen_y;
        int hud_width = hudBottomRight.x - hudTopLeft.x;
        int hud_height = hudBottomRight.y - hudTopLeft.y;
        int hud_center_x = hud_width / 2;
        int hud_center_y = hud_height / 2;
        float target_angle_vs_player = 180-(target->azymuth - this->heading);
        // Angle en radians (attention : target_angle_vs_player semble en degrés ici)
        float angle_rad = target_angle_vs_player * M_PI / 180.0f;

        // Direction radiale (du centre vers px,py) = même direction que x_offset/y_offset
        float radial_x = sinf(angle_rad);
        float radial_y = -cosf(angle_rad);

        // Direction tangentielle (perpendiculaire au rayon)
        float tang_x =  cosf(angle_rad);
        float tang_y =  sinf(angle_rad);
        const int S = 4;

        // Tip : sur le cercle
        int tip_x = (int)(position.x + radial_x * circle_size);
        int tip_y = (int)(position.y + radial_y * circle_size);


        // Base : à l'extérieur du cercle, écartée tangentiellement
        int base1_x = tip_x + (int)(radial_x * S + tang_x * S);
        int base1_y = tip_y + (int)(radial_y * S + tang_y * S);
        int base2_x = tip_x + (int)(radial_x * S - tang_x * S);
        int base2_y = tip_y + (int)(radial_y * S - tang_y * S);

        fb->line(tip_x, tip_y, base1_x, base1_y, 223);
        fb->line(tip_x, tip_y, base2_x, base2_y, 223);
        fb->line(base1_x, base1_y, base2_x, base2_y, 223);
                
        if (project_to_screen(this->current_target->position, target_screen_x, target_screen_y)) {
            if (this->is_3d_cockpit == false) {
                target_screen_x = target_screen_x - hudCenter.x + hud_center_x + hudTopLeft.x;
                target_screen_y = target_screen_y - hudCenter.y + hud_center_y + hudTopLeft.y;
            }
            RLEShape *tg = hud->TARG->SHAPSET->GetShape(1);
            int shape_width = tg->GetWidth();
            int shape_height = tg->GetHeight();
            Point2D target_pos = {target_screen_x, target_screen_y};
            target_pos.x -= shape_width / 2;
            target_pos.y -= shape_height / 2;
            tg->SetPosition(&target_pos);
            fb->drawShapeWithBox(tg, 0,fb->width,0, fb->height);
            if (locked) {
                Point2D tmsd_pos = {target_screen_x, target_screen_y};
                tmsd_pos.x -= hud->MISD->SHAP->GetWidth() / 2;
                tmsd_pos.y -= hud->MISD->SHAP->GetHeight() / 2;
                hud->MISD->SHAP->SetPosition(&tmsd_pos);
                
                fb->drawShapeWithBox(hud->MISD->SHAP, 0,fb->width,0, fb->height);
            }
        }
    }
}
void SCCockpit::RenderIrTargetHud(Point2D position, FrameBuffer *fb, CHUD *hud, Point2D hudTopLeft, Point2D hudBottomRight, Point2D hudCenter) {
    if (!fb) {
        fb = VGA.getFrameBuffer();
    }
    static float msd_x = position.x;
    static float msd_y = position.y;
    
    if (this->current_target != nullptr) {
        int target_screen_x, target_screen_y;
        int hud_width = hudBottomRight.x - hudTopLeft.x;
        int hud_height = hudBottomRight.y - hudTopLeft.y;
        int hud_center_x = hud_width / 2;
        int hud_center_y = hud_height / 2;
                
        if (project_to_screen(this->current_target->position, target_screen_x, target_screen_y)) {
            if (this->is_3d_cockpit == false) {
                target_screen_x = target_screen_x - hudCenter.x + hud_center_x + hudTopLeft.x;
                target_screen_y = target_screen_y - hudCenter.y + hud_center_y + hudTopLeft.y;
            }
            RLEShape *tg = hud->CROS->SHAP;
            int shape_width = tg->GetWidth();
            int shape_height = tg->GetHeight();
            Point2D target_pos = {target_screen_x, target_screen_y};
            target_pos.x -= shape_width / 2;
            target_pos.y -= shape_height / 2;
            tg->SetPosition(&target_pos);
            fb->drawShapeWithBox(tg, 0,fb->width,0, fb->height);
        }
    }
}
static void placeShapeOrigin(RLEShape *shape, Point2D point);

void SCCockpit::RenderHUD(Point2D position, FrameBuffer *fb) {
    if (!fb) {
        fb = VGA.getFrameBuffer();
    }
    Point2D hud_top_left;
    Point2D hud_bottom_right;
    Point2D hud_center;
    CHUD *hud = nullptr;
    switch (this->face) {
        case CockpitFace::CP_FRONT:
            this->RenderTextTags(position, fb, this->hud->small_hud, this->font);
            hud_top_left = {
                position.x + this->hud->small_hud->HINF->left,
                position.y + this->hud->small_hud->HINF->top
            };
            hud_bottom_right = {
                position.x + this->hud->small_hud->HINF->right,
                position.y + this->hud->small_hud->HINF->bottom
            };
            hud_center = {
                this->hud->small_hud->HINF->center_x,
                this->hud->small_hud->HINF->center_y
            };
            hud = this->hud->small_hud;
        break;
        case CockpitFace::CP_BIG:
            this->RenderTextTags(position, fb, this->hud->large_hud, this->big_font);
            hud_top_left = {
                position.x + this->hud->large_hud->HINF->left,
                position.y + this->hud->large_hud->HINF->top
            };
            hud_bottom_right = {
                position.x + this->hud->large_hud->HINF->right,
                position.y + this->hud->large_hud->HINF->bottom
            };
            hud_center = {
                this->hud->large_hud->HINF->center_x,
                this->hud->large_hud->HINF->center_y
            };
            hud = this->hud->large_hud;
        default:
        break;
    }
    // flight path marker (LADD VECT, sub_89D4D; placed by sub_16988, drawn every frame by sub_1A7BC), clipped to
    // the HUD box
    if (hud != nullptr && hud->LADD != nullptr && hud->LADD->VECT != nullptr && hud->LADD->VECT->SHAP != nullptr &&
        this->player_plane != nullptr) {
        Point2D marker = this->flightPathMarker(position);
        placeShapeOrigin(hud->LADD->VECT->SHAP, marker);
        fb->drawShapeWithBox(hud->LADD->VECT->SHAP, hud_top_left.x, hud_bottom_right.x, hud_top_left.y,
                             hud_bottom_right.y);
    }
    // HUD warnings (seg022): COLL (loc_198F4) while the load factor needed to pull out before the ground is over
    // 4.0 (sub_46889) after the first frames; STAL (loc_19978) on the stall flag (dynamics +75h bit 6); FUEL
    // (loc_199F7) when the fuel is under 1/8 of the capacity (+6Dh < +69h / 8) and the jet is not stalling. Each is
    // drawn at the HUD origin with its own shape offsets (sub_1A7CD with a (0, 0) offset).
    if (hud != nullptr && this->player_plane != nullptr) {
        bool stalled = this->player_plane->wing_stall > 0;
        bool low_fuel = false;
        if (auto *jp = dynamic_cast<SCJetpPlane *>(this->player_plane)) {
            low_fuel = jp->fuelKg() < jp->fuelCapacityKg() / 8.0f;
        }
        CHUD_SHAPE *warnings[3] = {
            this->player_plane->pullOutLoadFactor() > 4.0f && this->frames_in_flight > 2 ? hud->COLL : nullptr,
            stalled ? hud->STAL : nullptr,
            low_fuel && !stalled ? hud->FUEL : nullptr,
        };
        for (CHUD_SHAPE *w : warnings) {
            if (w != nullptr && w->SHAP != nullptr) {
                w->SHAP->SetPosition(&position);
                fb->drawShape(w->SHAP);
            }
        }
    }
    if (this->player_plane->weaps_load.size() > 0 &&
        this->player_plane->weaps_load[this->player_plane->selected_weapon] != nullptr) {
        int weapon_id = this->player_plane->weaps_load[this->player_plane->selected_weapon]->objct->wdat->weapon_id;
        CHUD_SHAPE *lcos = this->hud->small_hud->LCOS;
        CHUD_SHAPE *strf = this->hud->small_hud->STRF;
        if (this->face == CockpitFace::CP_BIG) {
            lcos = this->hud->large_hud->LCOS;
            strf = this->hud->large_hud->STRF;
        }
        switch (this->weapon_mode) {
            case Hud_weapon_mode::WM_HUD_LCOS:
                this->RenderTargetingReticle(fb, lcos, hud_top_left, hud_bottom_right, hud_center);
                break;
            case Hud_weapon_mode::WM_HUD_CCIP:
                this->RenderBombSight(fb,hud_top_left, hud_bottom_right, hud_center);
                break;
            case Hud_weapon_mode::WM_HUD_CCRP:
                this->RenderCCRPSight(fb, hud_top_left, hud_bottom_right, hud_center);
                break;
            case Hud_weapon_mode::WM_HUD_IRST:
                this->RenderIrTargetHud(position, fb, hud, hud_top_left, hud_bottom_right, hud_center);
                break;
            case Hud_weapon_mode::WM_HUD_SRM:
            case Hud_weapon_mode::WM_HUD_LRM:
                this->RenderMissileHud(position, fb, hud, hud_top_left, hud_bottom_right, hud_center);
                break;
            case Hud_weapon_mode::WM_HUD_STRAF:
                this->RenderStraffingReticle(fb, strf, hud_top_left, hud_bottom_right, hud_center);
                break;
            case Hud_weapon_mode::WM_HUD_NONE:
                break;
            default:
                break;
        }
    }    
}
void SCCockpit::RenderTextTags(Point2D position, FrameBuffer *fb, CHUD *hud, RSFont *font) {
    if (!fb) {
        fb = VGA.getFrameBuffer();
    }
    Point2D alti{0,0};

    printTTAG(position, hud->TTAG->CLSR, "CLSR", fb, font);
    printTTAG(position, hud->TTAG->TARG, "TARG", fb, font);
    printTTAG(position, hud->TTAG->NUMW, "NUMW", fb, font);
    printTTAG(position, hud->TTAG->HUDM, "HUDM", fb, font);
    printTTAG(position, hud->TTAG->IRNG, "IRNG", fb, font);
    printTTAG(position, hud->TTAG->GFRC, "GFRC", fb, font);
    printTTAG(position, hud->TTAG->MAXG, "MAXG", fb, font);
    printTTAG(position, hud->TTAG->MACH, "MACH", fb, font);
    printTTAG(position, hud->TTAG->WAYP, "WAYP", fb, font);
    printTTAG(position, hud->TTAG->RALT, "RALT", fb, font);
    printTTAG(position, hud->TTAG->LNDG, "LNDG", fb, font);
    printTTAG(position, hud->TTAG->FLAP, "FLAP", fb, font);
    printTTAG(position, hud->TTAG->SPDB, "SPDB", fb, font);
    printTTAG(position, hud->TTAG->THRO, "THRO", fb, font);
    // TAPES option (byte_72362): off, the altitude and airspeed tapes are not drawn (ALTI loc_196DB, ASPD
    // loc_19807 draw only when it is set) and neither is the CALA tag (loc_1A796 copies it to the tag's visible
    // byte +1Ah, tested by loc_1B692).
    if (SCGameOptions::get(SCGameOptions::TAPES)) {
        printTTAG(position, hud->TTAG->CALA, "CALA", fb, font);
        this->RenderAltiBandRoll(position, fb, font, hud->ALTI);
        this->RenderSpeedBandRoll(position, fb, font, hud->ASPD);
    }
    this->RenderHeadingCompas(position, fb, font, hud->HEAD);
    // LADDER option (byte_72361, loc_1B9C3): with it off the pitch ladder is not drawn
    if (SCGameOptions::get(SCGameOptions::LADDER)) {
        this->RenderPitchLadder(position, hud, fb, font);
    }
}

// HUD tapes (ALTI / ASPD / HEAD), as STRIKE.EXE's gauge objects draw them. Constructors sub_89F00 (ALTI), sub_8A5E0
// (ASPD) and sub_89850 (HEAD) read the chunk's INFO as shorts, all relative to the HUD centre (the position passed
// here, HINF centre):
//   i0..i3  clip window x1, y1, x2, y2 (inclusive); the numbers are clipped to it too
//   i4, i5  where the tick strip SHAP is drawn (once: the strip holds every tick of the window)
//   i6, i7  reference point: the caret (ALTI, ASPD, HEAD) and the SHP2 marker
//   i8      value units per graduation; i9 graduations from the shown value to the first number; i10 pixels per
//           graduation (scale (i10 << 8) / i8 in 8.8); i11 divisor of the printed numbers
//   i12...  the number points (x, y): 5 for the vertical tapes, 4 for HEAD
// Update (loc_1AE61 / loc_1B0B5): rem = v % i8, the tape scrolls by (rem * scale) >> 8 (down for the vertical tapes,
// left for HEAD) and the numbers start at the graduation under v plus (minus for HEAD) i9 graduations. Only that first
// value is clamped (loc_1AF1F), so the speed tape shows 0, -5, -10 below a parked jet's 0.
namespace {
struct HudTape {
    int i[22]{};
    int count{0};
    int scale{0};
};

HudTape readHudTape(const CHUD_SHAPE *shape) {
    HudTape t;
    size_t n = shape->INFO.size() / 2;
    t.count = (int) (n < 22 ? n : 22);
    for (int k = 0; k < t.count; k++) {
        t.i[k] = (int16_t) ((uint16_t) shape->INFO[2 * k] | ((uint16_t) shape->INFO[2 * k + 1] << 8));
    }
    if (t.count > 10 && t.i[8] != 0) {
        t.scale = (t.i[10] << 8) / t.i[8];
    }
    return t;
}

// ALTI number (loc_1B81D): the value in hundreds of feet as "00,d" / "0d,d" / "dd,d"; 4 digits or more put an 'X'
// first, a negative value a '-' (the HUD font's ',' is the point on screen)
std::string altitudeTapeNumber(int n) {
    std::string digits = std::to_string(n < 0 ? -n : n);
    std::string s;
    if (digits.size() == 1) {
        s = "00," + digits;
    } else if (digits.size() == 2) {
        s = std::string("0") + digits[0] + "," + digits[1];
    } else {
        std::string last = digits.substr(digits.size() - 3);
        s = last.substr(0, 2) + "," + last[2];
        if (digits.size() > 3) {
            s[0] = 'X';
        }
    }
    if (n < 0) {
        s[0] = '-';
    }
    return s;
}
} // namespace

// the original draws a HUD shape with its own origin on the point (the shape's left / top extents reach out from
// it); the remake's RLEShape takes its position as the top-left corner of those extents
static void placeShapeOrigin(RLEShape *shape, Point2D point) {
    Point2D corner = {point.x - shape->GetLeft(), point.y - shape->GetTop()};
    shape->SetPosition(&corner);
}

// a tape number at (x, y) (the original lowers the point by one, sub_1B4F7), left-aligned, right-aligned (ASPD,
// loc_1B72D) or centred (HEAD, loc_1B7A4), clipped to the tape's window
static void printTapeNumber(FrameBuffer *fb, RSFont *font, int x, int y, const std::string &txt, int justify) {
    int width = fb->getJustifiedTextWidth(font, txt, 1);
    if (justify == TEXT_JUSTIFY_RIGHT) {
        x -= width;
    } else if (justify == TEXT_JUSTIFY_CENTER) {
        x -= width / 2;
    }
    Point2D p = {x, y - 1};
    fb->printText(font, &p, (char *) txt.c_str(), 0, 0, (uint32_t) txt.length(), 1, 2);
}

static void drawVerticalHudTape(FrameBuffer *fb, RSFont *font, CHUD_SHAPE *shape, const HudTape &t, Point2D origin,
                                int v, int vmin, int vmax, bool altitude) {
    int rem = v % t.i[8];
    int base = v - rem;
    int dy = (rem * t.scale) >> 8;
    int x1 = origin.x + t.i[0], y1 = origin.y + t.i[1], x2 = origin.x + t.i[2], y2 = origin.y + t.i[3];
    Point2D strip = {origin.x + t.i[4], origin.y + t.i[5] + dy};
    if (shape->SHAP != nullptr) {
        placeShapeOrigin(shape->SHAP, strip);
        fb->drawShapeWithBox(shape->SHAP, x1, x2, y1, y2);
    }
    int w = base + t.i[9] * t.i[8];
    w = (std::clamp)(w, vmin, vmax);
    fb->setTextClip(x1, x2, y1, y2);
    for (int k = 0; k < 5 && 12 + 2 * k + 1 < t.count; k++) {
        int n = t.i[11] != 0 ? w / t.i[11] : w;
        std::string txt = altitude ? altitudeTapeNumber(n) : std::to_string(n);
        printTapeNumber(fb, font, strip.x + t.i[12 + 2 * k], strip.y + t.i[13 + 2 * k], txt,
                        altitude ? TEXT_JUSTIFY_LEFT : TEXT_JUSTIFY_RIGHT);
        w -= t.i[8];
    }
    fb->clearTextClip();
}

void SCCockpit::RenderAltiBandRoll(Point2D origin, FrameBuffer *fb, RSFont *sfont, CHUD_SHAPE *alti_band) {
    if (!fb) fb = VGA.getFrameBuffer();
    HudTape t = readHudTape(alti_band);
    if (t.count < 22 || t.i[8] == 0) {
        return;
    }
    // sub_196F3 (GOG 12854): whole feet above sea level, altitude * 839/256 floored, 0..99000
    int feet = (std::clamp)((int) floorf(this->altitude * 839.0f / 256.0f), 0, 99000);
    drawVerticalHudTape(fb, sfont, alti_band, t, origin, feet, 0, 99000, true);
    // caret (sub_1B304): a line one 'A' wide ending at the reference point, on the tape's left
    RLEShape *a = sfont->GetShapeForChar('A');
    int caret = a != nullptr ? a->GetWidth() : 4;
    int cx = origin.x + t.i[6], cy = origin.y + t.i[7];
    fb->line(cx - caret, cy, cx, cy, 223);
    // SHP2, the ground marker (sub_196F3, obj+1Ah): below the caret by the height above the ground on the tape's
    // scale, shown while inside the window's height
    if (alti_band->SHP2 != nullptr) {
        int gy = t.i[7] + ((this->radar_altitude_ft * t.scale) >> 8);
        if (gy >= t.i[1] && gy <= t.i[3]) {
            Point2D marker = {cx, origin.y + gy};
            placeShapeOrigin(alti_band->SHP2, marker);
            fb->drawShapeWithBox(alti_band->SHP2, 0, 319, origin.y + t.i[1], origin.y + t.i[3]);
        }
    }
}

void SCCockpit::RenderSpeedBandRoll(Point2D origin, FrameBuffer *fb, RSFont *sfont, CHUD_SHAPE *speed_band) {
    if (!fb) fb = VGA.getFrameBuffer();
    HudTape t = readHudTape(speed_band);
    if (t.count < 22 || t.i[8] == 0) {
        return;
    }
    float speed_in_knots = this->speed;
    // ASPD update (sub_1981F): with byte_72366 (S key) the tape shows calibrated airspeed, the true airspeed times
    // sqrt(density at the jet's altitude / (330/256)), the density from the air density lookup sub_46DA3, i.e.
    // DATA\AIRDENS.TBL / 1024 (sea level 1322 -> 1.291, so the factor is about 1 at sea level), the table the bomb
    // and parachute drag use.
    if (SCGameOptions::get(SCGameOptions::CALIBRATED_AIRSPEED)) {
        static RSAirdens hud_airdens;
        if (!hud_airdens.isLoaded()) {
            TreEntry *airdens_entry = AssetManager::getInstance().GetEntryByName("..\\..\\DATA\\AIRDENS.TBL");
            if (airdens_entry != nullptr) {
                hud_airdens.initFromRam(airdens_entry->data, airdens_entry->size);
            }
        }
        if (hud_airdens.isLoaded()) {
            float rho = hud_airdens.rawAt(this->altitude) / 1024.0f;
            speed_in_knots *= sqrtf(rho / (330.0f / 256.0f));
        } else {
            float f = (std::clamp)(this->altitude * 3.28084f / 1000.0f, 0.0f, 74.0f);
            int i = (std::min)((int)f, 73);
            float rho = ro[i] + (ro[i + 1] - ro[i]) * (f - (float)i);
            speed_in_knots *= sqrtf(rho / ro[0]);
        }
    }
    int knots = (std::clamp)((int) speed_in_knots, 0, 2000);
    drawVerticalHudTape(fb, sfont, speed_band, t, origin, knots, 0, 2000, false);
    // caret: a line one 'A' wide starting at the reference point, on the tape's right
    RLEShape *a = sfont->GetShapeForChar('A');
    int caret = a != nullptr ? a->GetWidth() : 4;
    int cx = origin.x + t.i[6], cy = origin.y + t.i[7];
    fb->line(cx, cy, cx + caret, cy, 223);
}

void SCCockpit::RenderHeadingCompas(Point2D origin, FrameBuffer *fb, RSFont *sfont, CHUD_SHAPE *heading_band) {
    if (!fb) fb = VGA.getFrameBuffer();
    HudTape t = readHudTape(heading_band);
    if (t.count < 20 || t.i[8] == 0) {
        return;
    }
    // whole degrees; the remake keeps the heading as a float (180 reads 179.99), so it is rounded
    int v = ((int) lroundf(this->heading) % 360 + 360) % 360;
    int rem = v % t.i[8];
    int base = v - rem;
    int dx = -((rem * t.scale) >> 8);
    int x1 = origin.x + t.i[0], y1 = origin.y + t.i[1], x2 = origin.x + t.i[2], y2 = origin.y + t.i[3];
    Point2D strip = {origin.x + t.i[4] + dx, origin.y + t.i[5]};
    if (heading_band->SHAP != nullptr) {
        placeShapeOrigin(heading_band->SHAP, strip);
        fb->drawShapeWithBox(heading_band->SHAP, x1, x2, y1, y2);
    }
    // numbers left to right from i9 graduations left of the graduation under the heading, wrapping at 0 / 359
    int w = base - t.i[9] * t.i[8];
    if (w < 0) {
        w += 360;
    }
    fb->setTextClip(x1, x2, y1, y2);
    for (int k = 0; k < 4; k++) {
        int n = t.i[11] != 0 ? w / t.i[11] : w;
        printTapeNumber(fb, sfont, strip.x + t.i[12 + 2 * k], strip.y + t.i[13 + 2 * k], std::to_string(n),
                        TEXT_JUSTIFY_CENTER);
        w += t.i[8];
        if (w > 359) {
            w -= 360;
        }
    }
    fb->clearTextClip();
    // centre caret: a vertical line from 3 above the reference point down to it
    int cx = origin.x + t.i[6], cy = origin.y + t.i[7];
    fb->line(cx, cy - 3, cx, cy, 223);
    // SHP2, the waypoint marker (sub_193F4): along the tape by the bearing to the waypoint, clamped to the window,
    // at the reference point's height
    if (heading_band->SHP2 != nullptr && this->waypoint_active) {
        float way_diff = fmodf(this->way_az - this->heading + 540.0f, 360.0f) - 180.0f;
        int mx = t.i[6] + (((int) way_diff * t.scale) >> 8);
        mx = (std::clamp)(mx, t.i[0], t.i[2]);
        Point2D marker = {origin.x + mx, cy};
        placeShapeOrigin(heading_band->SHP2, marker);
        fb->drawShapeWithBox(heading_band->SHP2, x1 - 5, x2 + 5, 0, 199);
    }
}
// Flight path marker point (sub_16988): the jet's velocity projected with the view's own projection, in screen
// coordinates; on the boresight (the HUD centre) when the jet is parked, as on the original's screen.
Point2D SCCockpit::flightPathMarker(Point2D centre) {
    Point2D marker = centre;
    if (this->player_plane == nullptr) {
        return marker;
    }
    Vector3D v = this->player_plane->velocity;
    if (this->player_plane->airspeed > 0 && v.Length() > 0.001f) {
        v.Normalize();
        Vector3D ahead = this->cockpit_camera.getPosition() + v * 1000.0f;
        int mx = 0, my = 0;
        if (this->project_to_screen(ahead, mx, my)) {
            marker = {mx, my};
            // project_to_screen gives 320x200 screen pixels, but the HUD is drawn into its own buffer whose
            // centre (centre) lands on the HUD's HINF centre on screen: move the marker into that buffer.
            // Parked (no velocity) the marker stays at the centre, which hid this; in flight the marker and the
            // pitch ladder that slides with it were drawn outside the HUD box and clipped away.
            CHUD *h = this->hud == nullptr ? nullptr
                      : (this->face == CockpitFace::CP_BIG ? this->hud->large_hud : this->hud->small_hud);
            if (!this->is_3d_cockpit && h != nullptr && h->HINF != nullptr) {
                marker.x += centre.x - h->HINF->center_x;
                marker.y += centre.y - h->HINF->center_y;
            }
        }
    }
    return marker;
}

// Pitch ladder, as STRIKE.EXE's LADD gauge (constructor sub_8D0A0, update loc_1B8C8, draw loc_1B95E). LADD INFO
// shorts: s0 pixels per 5 degrees, s1 gap from the ladder's centre to a bar, s2 bar length, s3 end-tick length, s4
// label spacer (label centre at s1 + s2 + s4), s5 rungs drawn (9).
//  - u is the horizon's direction on screen (the roll), v = (u.y, -u.x) points up.
//  - the ladder's centre slides along u with the flight path marker: C = centre + ((FPM - centre) . u) u.
//  - rungs: N = the multiple of 5 nearest the pitch, at C + (N - pitch) s0 / 5 v; s5 rungs from N - (s5 / 2) x 5,
//    s0 apart.
//  - horizon: one solid line out to +-(s1 + s2 + s4) u. Other rungs: bars from +-s1 to +-(s1 + s2) along u, dashed
//    below the horizon, with solid end ticks s3 long pointing toward the horizon; a label centred at
//    +-(s1 + s2 + s4) u on the rung's height, no sign, folded past 90.
//  - lines and labels are clipped to the HUD box (HINF); nothing is skipped whole.
void SCCockpit::RenderPitchLadder(Point2D center, CHUD *hud, FrameBuffer *fb, RSFont *ft) {
    if (!fb) fb = VGA.getFrameBuffer();
    if (hud == nullptr || hud->LADD == nullptr || hud->HINF == nullptr) return;
    SLADD *ladd = hud->LADD;
    if (ladd->INFO.size() < 12) return;
    auto s = [&ladd](int k) {
        return (int) (int16_t) ((uint16_t) ladd->INFO[2 * k] | ((uint16_t) ladd->INFO[2 * k + 1] << 8));
    };
    const float s0 = (float) s(0), s1 = (float) s(1), s2 = (float) s(2), s3 = (float) s(3), s4 = (float) s(4);
    const int rungs = s(5);
    const int bx1 = center.x + hud->HINF->left;
    const int by1 = center.y + hud->HINF->top;
    const int bx2 = center.x + hud->HINF->right;
    const int by2 = center.y + hud->HINF->bottom;
    const int color = 223;

    const float rollRad = this->roll * (float) M_PI / 180.0f;
    const float ux = cosf(rollRad), uy = sinf(rollRad);
    const float vx = uy, vy = -ux;

    Point2D fpm = this->flightPathMarker(center);
    float drift = (float) (fpm.x - center.x) * ux + (float) (fpm.y - center.y) * uy;
    float cx = (float) center.x + drift * ux;
    float cy = (float) center.y + drift * uy;

    int nearest = (int) floorf((this->pitch + 2.5f) / 5.0f) * 5;
    float ref = ((float) nearest - this->pitch) * s0 / 5.0f;
    int value = nearest - (rungs >> 1) * 5;
    float along = ref - (float) (rungs >> 1) * s0;
    auto px = [](float f) { return (int) floorf(f); };

    for (int r = 0; r < rungs; r++, value += 5, along += s0) {
        float rx = cx + along * vx;
        float ry = cy + along * vy;
        if (value == 0) {
            float l = s1 + s2 + s4;
            fb->lineWithBox(px(rx), px(ry), px(rx + l * ux), px(ry + l * uy), color, bx1, bx2, by1, by2);
            fb->lineWithBox(px(rx), px(ry), px(rx - l * ux), px(ry - l * uy), color, bx1, bx2, by1, by2);
            continue;
        }
        float tick = value < 0 ? s3 : -s3;
        for (int side = -1; side <= 1; side += 2) {
            float inner = (float) side * s1, outer = (float) side * (s1 + s2);
            int ox = px(rx + outer * ux), oy = px(ry + outer * uy);
            if (value < 0) {
                // dashed below the horizon: 2 pixels on, 2 off from each bar's left end, as on the original's screen
                fb->lineWithBoxDashed(px(rx + inner * ux), px(ry + inner * uy), ox, oy, color, bx1, bx2, by1, by2, 2, 2);
            } else {
                fb->lineWithBox(px(rx + inner * ux), px(ry + inner * uy), ox, oy, color, bx1, bx2, by1, by2);
            }
            fb->lineWithBox(ox, oy, px(rx + outer * ux + tick * vx), px(ry + outer * uy + tick * vy), color, bx1, bx2,
                            by1, by2);
            int shown = std::abs(value);
            if (shown > 90) {
                shown = 180 - shown;
            }
            std::string txt = std::to_string(shown);
            float label = (float) side * (s1 + s2 + s4);
            int w = fb->getJustifiedTextWidth(ft, txt, 1) >> 1;
            Point2D p = {px(rx + label * ux) - w, px(ry + label * uy)};
            fb->setTextClip(bx1, bx2, by1, by2);
            fb->printText(ft, &p, (char *) txt.c_str(), 0, 0, (uint32_t) txt.length(), 1, 2);
            fb->clearTextClip();
        }
    }
}

bool SCCockpit::RenderOverlayAnimation(RSImageSet *overlay_animation) {
    if (overlay_animation == nullptr) {
        return true;
    }
    static int frame_counter = 0;
    if (frame_counter == 0) {
        frame++;
    }
    if (frame >= overlay_animation->GetNumImages()) {
        return true;
    }
    frame_counter = (frame_counter + 1) % 12; // Avancer d'une frame tous les 3 appels
    FrameBuffer *fb = VGA.getFrameBuffer();
    RLEShape *anframe = overlay_animation->GetShape(frame);
    Point2D pos = {0,0};
    anframe->SetPosition(&pos);
    fb->drawShape(anframe);
    return false;
}

bool SCCockpit::RenderEjectionAnimation() {
    bool upscale = VGA.upscale;
    bool wide_screen = VGA.wide_screen;
    bool is_done = false;
    VGA.upscale = false;
    VGA.wide_screen = false;
    VGA.activate();
    VGA.setPalette(&this->palette);
    FrameBuffer *fb = VGA.getFrameBuffer();
    fb->clear();
    RLEShape *eject_bg = this->cockpit->EJEC.GetShape(1);
    Point2D pos = {0,0};
    eject_bg->SetPosition(&pos);
    fb->drawShape(eject_bg);
    is_done = this->RenderOverlayAnimation(this->eject_animation_frames);
    VGA.vSync();
    VGA.upscale = upscale;
    VGA.wide_screen = wide_screen;
    
    return is_done;
}

bool SCCockpit::RenderCrashAnimationP1() {
    bool upscale = VGA.upscale;
    bool wide_screen = VGA.wide_screen;
    bool is_done = false;
    VGA.upscale = false;
    VGA.wide_screen = false;
    VGA.activate();
    VGA.setPalette(&this->palette);
    FrameBuffer *fb = VGA.getFrameBuffer();
    fb->clear();
    RLEShape *eject_bg = this->cockpit->EJEC.GetShape(2);
    Point2D pos = {0,0};
    eject_bg->SetPosition(&pos);
    fb->drawShape(eject_bg);
    is_done = this->RenderOverlayAnimation(this->crashed_animation_frames_p1);
    VGA.vSync();
    VGA.upscale = upscale;
    VGA.wide_screen = wide_screen;
    
    return is_done;
}

bool SCCockpit::RenderCrashAnimationP2() {
    bool upscale = VGA.upscale;
    bool wide_screen = VGA.wide_screen;
    bool is_done = false;
    VGA.upscale = false;
    VGA.wide_screen = false;
    VGA.activate();
    VGA.setPalette(&this->palette);
    FrameBuffer *fb = VGA.getFrameBuffer();
    fb->clear();
    RLEShape *eject_bg = this->cockpit->ARTP.GetShape(0);
    Point2D pos = {0,0};
    eject_bg->SetPosition(&pos);
    fb->drawShape(eject_bg);
    is_done = this->RenderOverlayAnimation(this->crashed_animation_frames_p2);
    VGA.vSync();
    VGA.upscale = upscale;
    VGA.wide_screen = wide_screen;
    
    return is_done;
}
