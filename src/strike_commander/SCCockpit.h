//
//  SCCockpit.h
//  libRealSpace
//
//  Created by Rémi LEONARD on 02/09/2024.
//  Copyright (c) 2014 Fabien Sanglard. All rights reserved.
//
#pragma once
#ifndef __libRealSpace__SCCockpit__
#define __libRealSpace__SCCockpit__

#include "precomp.h"


struct HudLine {
    Point2D start;
    Point2D end;
};

class SCCockpit {
protected:
    AssetManager &Assets = AssetManager::getInstance();
    RSFontManager &FontManager = RSFontManager::getInstance();
    RSMixer &Mixer = RSMixer::getInstance();
    RSVGA &VGA = RSVGA::getInstance();
    SCMouse &Mouse = SCMouse::getInstance();
    std::vector<HudLine> horizon;
    RSFont *font;
    RSFont *big_font;
    std::unordered_map<uint32_t, uint8_t> palette_lut;
    std::unordered_map<std::string, std::string> hud_text_tags;
    bool palette_lut_dirty = true;
    // PALFADE.IFF FTBL/FADE, rows of 256 (GOG keeps it at DS:51D8): see-through colours of cockpit shapes
    std::vector<uint8_t> fade_tables;
    // GOG's blitter 7117:0002 with a fade range: texels in [first, first + count) become
    // fade_tables[(row + texel - first) * 256 + pixel underneath], the others are written as they are
    void drawShapeFaded(FrameBuffer *fb, RLEShape *shape, int first, int count, int row);
    int current_weapon_id{-1};
    Camera cockpit_camera;
    MISN_PART *current_target{nullptr};
    SCMissionActors *current_target_actor{nullptr};
    bool hit_animation_playing{false};
    int cpt_x{0};
    int spd_x{0};
    int cpt_y{0};
    int spd_y{0};
    int nbframes{0};
    MessageBus::SubscriptionId subscription_id{-1};
    void onEvent(const EventMessage &event);
    void onPlayerHit(const MissionEventActorHit &event);

    bool project_to_screen(Vector3D coord, int &Xout, int &Yout);
    void IdentifyRAWSContact(SCMissionActors *actor, FrameBuffer *fb, float headingRad, Point2D pmfd_left, Point2D raws_size, bool is_zoomed, int rsize);
    void RenderTargetingReticle(FrameBuffer *fb, CHUD_SHAPE *reticleShape, Point2D hudTopLeft, Point2D hudBottomRight, Point2D hudCenter);
    void RenderStraffingReticle(FrameBuffer *fb, CHUD_SHAPE *reticleShape, Point2D hudTopLeft, Point2D hudBottomRight, Point2D hudCenter);
    void RenderBombSight(FrameBuffer* fb, Point2D hudTopLeft, Point2D hudBottomRight, Point2D hudCenter);
    void RenderMFDS(Point2D mfds, FrameBuffer *fb);
    void RenderMissileHud(Point2D position, FrameBuffer *fb, CHUD *hud, Point2D hudTopLeft, Point2D hudBottomRight, Point2D hudCenter);
    void RenderIrTargetHud(Point2D position, FrameBuffer *fb, CHUD *hud, Point2D hudTopLeft, Point2D hudBottomRight, Point2D hudCenter);
    void RenderMFDSRadarImplementation(Point2D pmfd_left, float range, const char* mode_name, bool air_mode, FrameBuffer *fb);
    bool radarStatic(Point2D pmfd_left, FrameBuffer *fb);
    // the MFD's screen rectangle inside the monitor shape (MONI INFO words at bytes 7/9/11/13: x, y, width, height;
    // the radar object's +0x3B..+0x41 in the original)
    void radarScreen(Point2D pmfd_left, int &left, int &top, int &width, int &height);
    // AARD INFO (radar MFD constructor raw 0x8DB90 in IDA): word at byte 9 = scan width in degrees, +0x29 = half
    int radarHalfAngle();
    int radar_static_line{0};
    void RenderMFDSRadarSingleTargetImplementation(Point2D pmfd_left, float range, const char *mode_name, bool air_mode, FrameBuffer *fb);
    void BuildPaletteLUT();
    void printTTAG(Point2D pos, HUD_POS &tag, std::string name, FrameBuffer *fb, RSFont *font);
    
public:
    // seconds left for the message on show: sub_1EAC5 gives each queued message 800h (8.0 s), sub_1EA36 takes the
    // frame time off every frame and drops it at 0
    // Alt+P pause on (SCStrike): the message timer stands still and RenderPauseBox draws "game paused"
    bool paused{false};
    void RenderPauseBox(FrameBuffer *fb);
    void RenderViewLabel(FrameBuffer *fb, const std::string &label);
    // remake extra (not in STRIKE.EXE): top-right box with a wireframe outline of the selected target, seen with the
    // player's orientation, and its name
    void RenderTargetInset(FrameBuffer *fb);
    // the pilot's eye for CKPT INFO view entry `entry` (0 front, 1 left, 2 right, 3 rear, 4 zoomed), as a world
    // offset from the plane's position (sub_15155)
    Vector3D eyeOffset(int entry) const;
    float hud_offset_x{0.0f};
    float hud_offset_y{0.45f};
    // the 3D projection of CKPT INFO view entry `entry`: vertical FOV for the engine camera and the projection
    // centre as an offset in normalised device coordinates (the original's centre is (160,46) for the front view)
    void viewProjection(int entry, float &fovy, float &offset_x, float &offset_y) const;
    // a FOV of the original's files (the horizontal half-angle on the 320x200 screen, degrees) as the engine's
    // vertical FOV for a 320x200 picture
    static float fovyFromHalfAngle(float half_angle);
    VGAPalette palette;
    RSCockpit* cockpit{nullptr};
    RSHud* hud{nullptr};
    FrameBuffer *hud_framebuffer{nullptr};
    FrameBuffer *mfd_right_framebuffer{nullptr};
    FrameBuffer *mfd_left_framebuffer{nullptr};
    FrameBuffer *raws_framebuffer{nullptr};
    FrameBuffer *target_framebuffer{nullptr};
    FrameBuffer *alti_framebuffer{nullptr};
    FrameBuffer *speed_framebuffer{nullptr};
    FrameBuffer *comm_framebuffer{nullptr};
    FrameBuffer *debug_framebuffer{nullptr};
    float pitch{0.0f};
    float roll{0.0f};
    float yaw{0.0f};

    float speed{0.0f};
    float mach{0.0f};
    float altitude{0.0f};
    float heading{0.0f};
    int radar_altitude_ft{0};
    bool waypoint_active{false};

    float g_limit{0.0f};
    float g_load{0.0f};
    float pitch_speed{0.0f};
    float yaw_speed{0.0f};
    float roll_speed{0.0f};

    bool gear{false};
    bool flaps{false};
    bool airbrake{false};
    bool mouse_control{false};
    bool show_radars{false};
    bool show_weapons{false};
    bool show_damage{false};
    bool show_comm{false};
    bool show_cam{false};
    bool target_in_range{false};
    RadarMode radar_mode{RadarMode::AARD};
    int radar_zoom{1};
    // STRIKE.EXE radar ranges. Air (seg030 sub_1CF1F / sub_1CF64): nautical miles, from the AARD INFO maximum (F-16:
    // 80) down to a eighth of it, starting at the maximum. Ground (key handler seg030:1303, constructor sub_8DD3D):
    // range in metres from AGRD INFO (max 18250 at "1x", min 578.75 at "32x"), starting at the maximum.
    int air_range_nm{0};
    // sub_8DB90 (AARD loader): the working range starts at the shown range x 1852 x 2; the range keys (sub_1CF1F /
    // sub_1CF64) recompute it without the doubling, so it holds until the first range key
    bool air_range_doubled{true};
    float gnd_range{0.0f};
    int gnd_zoom{1};
    int airRadarMaxNm();
    float gndRadarMax();
    float gndRadarMin();
    float radarRange();
    void radarRangeStep(bool halve);
    int throttle{0};
    int comm_target{0};
    SCMissionActors *comm_actor{nullptr};
    float way_az{0};
    MISN_PART *target{nullptr};
    MISN_PART *player{nullptr};
    RSProf *player_prof{nullptr};
    std::vector<MISN_PART *> parts;
    std::vector<SCAiPlane *> ai_planes;
    Camera *cam;
    CockpitFace face{CockpitFace::CP_FRONT};
    Vector2D weapoint_coords;
    SCPlane *player_plane;
    SCMission *current_mission;
    uint8_t *nav_point_id{nullptr};
    Hud_weapon_mode weapon_mode{Hud_weapon_mode::WM_HUD_LCOS};
    // CCRP (weapon system +44h / +45h / +51h): designated ground point, its running miss distance, and the point the
    // HUD symbol shows (the designated point, else the ground 3000 ahead). Set by SCStrike every frame.
    bool ccrp_designated{false};
    Vector3D ccrp_point{0.0f, 0.0f, 0.0f};
    float ccrp_miss{0.0f};
    bool ccrp_visible{false};
    Vector3D ccrp_symbol_point{0.0f, 0.0f, 0.0f};
    void RenderCCRPSight(FrameBuffer *fb, Point2D hudTopLeft, Point2D hudBottomRight, Point2D hudCenter);
    Vector3D hud_eye_world = {0.0f, 0.0f, 0.0f};
    bool has_hud_eye_world = false;
    bool debug_print{false};
    // debug: RAWS contacts drawn with their range in km, and one text line per contact for the debugger log
    bool raws_debug{false};
    std::vector<std::string> raws_debug_lines;
    std::vector<std::pair<Point2D, std::string>> raws_debug_marks;
    bool raws_symbol_sheet{false};
    void RenderRAWSDebug(FrameBuffer *fb, Point2D centre, int r_outer, int r_inner);
    bool big_cockpit{false};
    bool is_3d_cockpit{false};
    bool is_f16_cockpit{true};
    bool is_shooting{false};
    RSImageSet* crashed_animation_frames_p1;
    RSImageSet* crashed_animation_frames_p2;
    RSImageSet* eject_animation_frames;
    Vector2D cannonAngularOffset = {0.0f, 0.0f};
    Vector3D targetImpactPointWorld = {0.0f, 0.0f, 0.0f};
    int frame{0};
    int frames_in_flight{0};   // word_70466: frames since the mission started
    SCCockpit();
    ~SCCockpit();
    virtual void init();
    void Update();
    virtual void Render(CockpitFace face);
    void RenderHUD();
    void RenderHUD(Point2D position, FrameBuffer *fb);
    void RenderMFDSWeapon(Point2D pmfd_right, FrameBuffer *fb);
    void RenderMFDSRadar(Point2D pmfd_left, float range, int mode, FrameBuffer *fb);
    void RenderMFDSComm(Point2D pmfd_left, int mode, FrameBuffer *fb);
    void RenderMFDSDamage(Point2D pmfd_left, FrameBuffer *fb);
    void RenderRAWS(Point2D pmfd_left, FrameBuffer *fb);
    void RenderRAWSBig(Point2D pmfd_left, FrameBuffer *fb);
    void RenderTargetWithCam(Point2D top_left, FrameBuffer *fb);
    void RenderAlti(Point2D alti_pos, FrameBuffer *fb);
    void RenderSpeedOmetter(Point2D speed_top_left, FrameBuffer *fb);
    void RenderMasterWarning(Point2D master_warning_pos, FrameBuffer *fb);
    bool RenderCommMessages(Point2D pmfd_text, FrameBuffer *fb);
    void RenderMFDSCamera(Point2D pmfd_left, FrameBuffer *fb);
    virtual void SetCommActorTarget(int target);
    virtual int CommMessageId(int line);
    // comm menu list build (seg016:0x2AC, switch on the option letter - 65h): whether option `opt` of `actor` is listed
    bool commOptionAvailable(SCMissionActors *actor, char opt);
    void RenderTextTags(Point2D position, FrameBuffer *fb, CHUD *hud, RSFont *font);
    void RenderAltiBandRoll(Point2D alti_top_left, FrameBuffer *fb, RSFont *font, CHUD_SHAPE *alti_band_roll);
    void RenderSpeedBandRoll(Point2D speed_top_left, FrameBuffer *fb, RSFont *sfont, CHUD_SHAPE *speed_band);
    void RenderHeadingCompas(Point2D heading_top_left, FrameBuffer *fb, RSFont *sfont, CHUD_SHAPE *heading_compas);
    void RenderPitchLadder(Point2D center, CHUD *hud, FrameBuffer *fb, RSFont *ft);
    Point2D flightPathMarker(Point2D centre);
    bool RenderOverlayAnimation(RSImageSet *overlay_animation);
    bool RenderEjectionAnimation();
    bool RenderCrashAnimationP1();
    bool RenderCrashAnimationP2();
};
#endif