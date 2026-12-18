//
//  SCJetpPlane.cpp
//  libRealSpace
//
//  Implementation de l'algorithme de vol reconstruit depuis STRIKE.EXE.
//  Chaque bloc renvoie a la section correspondante de
//  strike_commander_re/analysis/DATA_MODEL.md (§6.2) et PHYSICS.md.
//
//  Reperes :
//   - Monde  : X/Z horizontal, Y = altitude (convention deja etablie par SCPlane/RSArea).
//   - Corps (local, vx/vy/vz) : x = envergure (ASM c0), y = vertical/portance (ASM c2),
//     z = -nez (ASM c1) ; forward = {0,0,-1} donc "avancer" = vz < 0.
//
#include "precomp.h"
#include "../engine/gametimer.h"
#include "SCMissFixed.h"
#include <algorithm>
#include <cmath>

namespace {
constexpr float G_SI = 9.797f;          // strike.asm:144603, dword_6FFD7 = -2508 (24.8) = -9.797 m/s^2
constexpr float RAD2DEG_57_29 = 57.29578f; // dword_707B2 = 0x394B = 180/pi ; angles d'ecoulement en degres
constexpr float HREF_M = 11000.0f;      // altitude de reference du lapse de poussee

// Zone morte du servo d'attitude : l'ASM compare l'erreur (en 24.8) contre 56 brut,
// soit 56/256 = 0.21875 degre. Valeur physique reelle en degres.
constexpr float ATTITUDE_DEAD_ZONE_DEG = 0.21875f;

// dword_70454 (GOG DS:322B): the original's frame rate, at its measured average (GameTimer::ORIGINAL_FPS).
constexpr float ORIGINAL_FPS = GameTimer::ORIGINAL_FPS;
}

SCJetpPlane::SCJetpPlane() {
}

SCJetpPlane::SCJetpPlane(float LmaxDEF, float LminDEF, float Fmax, float Smax, float ELEVF_CSTE, float ROLLFF_CSTE,
                          float s, float W, float fuel_weight, float Mthrust, float b, float ie_pi_AR,
                          int MIN_LIFT_SPEED, RSArea *area, float x, float y, float z)
    : SCPlane(LmaxDEF, LminDEF, Fmax, Smax, ELEVF_CSTE, ROLLFF_CSTE, s, W, fuel_weight, Mthrust, b, ie_pi_AR,
              MIN_LIFT_SPEED, area, x, y, z) {
    // Valeurs de repli tant que object->entity->jdyn n'est pas encore attache par l'appelant
    // (loadFromEntity() les remplace par les vraies donnees JDYN/DYNM/THRS/STBL des que possible).
    this->mass_kg = W;
    this->empty_mass_kg = W;
    this->thrust_max_n = Mthrust;
    this->fuel_capacity_kg = fuel_weight;
    this->fuel_kg = fuel_weight;
    this->fuel = (int)this->fuel_kg;
    this->inverse_mass = (this->mass_kg > 0.0f) ? (1.0f / this->mass_kg) : 0.0f;
    // position/velocity sont l'etat maitre depuis updatePosition() : il faut les amorcer avec les
    // coordonnees de spawn, sinon ils restent a (0,0,0) (sous le sol -> crash immediat au chargement).
    this->position = Vector3D(x, y, z);
    this->velocity = Vector3D(0.0f, 0.0f, 0.0f);
    this->ptw.Clear();
    this->incremental.Clear();
}

SCJetpPlane::~SCJetpPlane() {
}

void SCJetpPlane::loadFromEntity() {
    if (this->entity_loaded) {
        return;
    }
    if (this->object == nullptr || this->object->entity == nullptr) {
        return;
    }

    RSEntity *entity = this->object->entity;

    this->empty_mass_kg = (float)entity->weight_in_kg;
    this->mass_kg = this->empty_mass_kg;
    this->thrust_max_n = (float)entity->thrust_in_newton;
    this->thrust_mil_fraction = entity->thrust_mil_fraction;
    this->thrust_ref_alt_fraction = entity->thrust_ref_alt_fraction;
    this->thrust_cutoff_alt_m = entity->thrust_cutoff_alt_raw * 100.0f;
    this->stability_gain = entity->stability_gain;
    this->parasite_drag = entity->parasite_drag;

    JDYN *jdyn = entity->jdyn;
    if (jdyn != nullptr) {
        this->fuel_capacity_kg = (float)jdyn->fuel_capacity;
        this->sfc = jdyn->sfc;
        this->drag_airbrake = jdyn->drag_airbrake;
        this->drag_gear = jdyn->drag_gear;
        this->ground_moment_1 = jdyn->ground_moment_1;
        this->ground_moment_2 = jdyn->ground_moment_2;
        this->rate_limit_dps = jdyn->rate_limit_dps;
        this->max_turn_rate_dps = jdyn->max_turn_rate_dps;
        this->stall_alpha_deg = (float)jdyn->stall_alpha_deg;
        this->wing_incidence_deg = (float)jdyn->wing_incidence_deg;
        this->flap_lift_increment_deg = (float)jdyn->flap_lift_increment_deg;
        this->pitch_rate_limit_dps = (float)jdyn->pitch_rate_limit_dps;
        this->control_speed_ms = jdyn->control_speed_ms;
        this->induced_drag_k = jdyn->induced_drag_k;
        this->lift_gain = jdyn->lift_gain;
        this->yaw_authority = (float)jdyn->yaw_authority; 
        this->pitch_stick_gain = (float)jdyn->pitch_stick_gain;
        this->pitch_load_gain = (float)jdyn->max_g;
    }

    this->fuel_kg = this->fuel_capacity_kg;
    this->fuel = (int)this->fuel_kg;
    this->updateMass();
    this->Mthrust = this->thrust_max_n;
    this->entity_loaded = true;

    if (!this->airdens.isLoaded()) {
        TreEntry *airdensEntry = AssetManager::getInstance().GetEntryByName("..\\..\\DATA\\AIRDENS.TBL");
        if (airdensEntry != nullptr) {
            this->airdens.initFromRam(airdensEntry->data, airdensEntry->size);
        }
    }

    printf(
        "SCJetpPlane::loadFromEntity jdyn=%p mass_kg=%.2f thrust_max_n=%.2f stability_gain=%.4f parasite_drag=%.4f\n",
        (void *)(this->object ? this->object->entity->jdyn : nullptr),
        this->mass_kg,
        this->thrust_max_n,
        this->stability_gain,
        this->parasite_drag
    );
    printf(
        "  wing_incidence_deg=%.2f flap_lift_increment_deg=%.2f stall_alpha_deg=%.2f\n",
        this->wing_incidence_deg,
        this->flap_lift_increment_deg,
        this->stall_alpha_deg
    );
    printf(
        "  lift_gain=%.4f induced_drag_k=%.4f yaw_authority=%.2f\n",
        this->lift_gain,
        this->induced_drag_k,
        this->yaw_authority
    );
    printf(
        "  pitch_stick_gain(jdyn65)=%.2f pitch_load_gain(jdyn67)=%.2f rate_limit_dps=%.2f max_turn_rate_dps=%.2f "
        "pitch_rate_limit_dps(champ15)=%.2f control_speed_ms=%.2f\n",
        this->pitch_stick_gain,
        this->pitch_load_gain,
        this->rate_limit_dps,
        this->max_turn_rate_dps,
        this->pitch_rate_limit_dps,
        this->control_speed_ms
    );
}

void SCJetpPlane::reloadDynamics() {
    float fuel_kg = this->fuel_kg;
    this->entity_loaded = false;
    this->loadFromEntity();
    this->fuel_kg = (std::min)(fuel_kg, this->fuel_capacity_kg);
    this->fuel = (int)this->fuel_kg;
    this->updateMass();
}

float SCJetpPlane::airDensity(float altitude_m) const {
    return this->airdens.densityAt(altitude_m);
}

float SCJetpPlane::throttleNotchToThrustFraction(float notch) const {
    // Aero_ThrottleThrustCurve : cran 0-10 (MIL 0-5 / PC 5-10).
    if (notch <= 0.0f) {
        return 0.0f;
    }
    if (notch <= 5.0f) {
        return (notch / 5.0f) * this->thrust_mil_fraction;
    }
    return this->thrust_mil_fraction + (1.0f - this->thrust_mil_fraction) * (notch - 5.0f) / 5.0f;
}

float SCJetpPlane::altitudeLapseFraction(float altitude_m) const {
    if (altitude_m <= HREF_M) {
        return 1.0f - (altitude_m / HREF_M) * (1.0f - this->thrust_ref_alt_fraction);
    }
        
    float denom = this->thrust_cutoff_alt_m - HREF_M;
    if (denom <= 0.0f) {
        return 0.0f;
    }
    float f = this->thrust_ref_alt_fraction - this->thrust_ref_alt_fraction * (altitude_m - HREF_M) / denom;
    return f > 0.0f ? f : 0.0f;
}

void SCJetpPlane::computeGravity() {
    this->gravity = G_SI;
    this->gravity_force = this->mass_kg * G_SI;
}

void SCJetpPlane::computeThrust() {
    int max_notch = (int) lroundf(10.0f * this->g_engine);
    if (this->thrust > max_notch * 10) {
        this->thrust = max_notch * 10;
    }
    float notch = this->thrust / 10.0f;
    float fraction = this->throttleNotchToThrustFraction(notch) * this->altitudeLapseFraction(this->y);
    this->thrust_force = this->thrust_max_n * fraction * this->g_engine;
    if (this->fuel_kg <= 0.0f) {
        this->thrust_force = 0.0f;
    }
    this->thrust_vector = Vector3D(0.0f, 0.0f, -this->thrust_force);
}

void SCJetpPlane::computeLift() {
    float V = sqrtf(this->vx * this->vx + this->vy * this->vy + this->vz * this->vz);
    if (V < 0.5f) {
        this->alpha_deg = this->beta_deg = this->alpha_eff_deg = 0.0f;
        this->ae = 0.0f;
        this->dynamic_pressure = 0.0f;
        this->lift_force = 0.0f;
        this->lift_vector = Vector3D(0.0f, 0.0f, 0.0f);
        this->side_vector = Vector3D(0.0f, 0.0f, 0.0f);
        this->wing_stall = 0;
        return;
    }

    this->alpha_deg = -RAD2DEG_57_29 * (this->vy / V);
    this->beta_deg = -RAD2DEG_57_29 * (this->vx / V);

    float ae_raw = this->alpha_deg + this->wing_incidence_deg;
    if (this->flaps > 0) {
        ae_raw += this->flap_lift_increment_deg;
    }

    // Decrochage -- Aero_ComputeLiftAndSideForce (DATA_MODEL.md §6.2, PHYSICS.md §5.2).
    // (A) SATURATION, toujours active : alpha_eff borne symetriquement AVANT le calcul de portance.
    //     Au-dela du seuil la portance PLAFONNE (pas de courbe post-decrochage).
    this->alpha_eff_deg = (std::clamp)(ae_raw, -this->stall_alpha_deg, this->stall_alpha_deg);
    //     La force laterale est coupee net si le derapage depasse le meme seuil (loc_482E7).
    bool side_stall = fabsf(this->beta_deg) > this->stall_alpha_deg;
    // (B) DEPART FRANC : portance forcee a zero (loc_481CF). Avion du joueur uniquement, sous option
    //     de realisme (regroupe word_70466 > 10 ET byte_72354 de l'ASM, cf. realistic_stall).
    bool hard_stall = fabsf(ae_raw) > this->stall_alpha_deg && this->realistic_stall &&
                      this->pilot != nullptr && this->pilot->actor_name == "PLAYER";

    this->wing_stall = hard_stall ? 1 : 0; // proxy de flags_75.bit6 (alerte) : seulement le depart franc
    this->ae = this->alpha_eff_deg;

    this->dynamic_pressure = 0.5f * this->airDensity(this->y) * V * V;

    // Portance + force laterale : Aero_ComputeLiftAndSideForce (DATA_MODEL.md §6.2).
    float k_lift = this->lift_gain * this->g_wing * this->dynamic_pressure;
    this->lift_force = hard_stall ? 0.0f : k_lift * this->alpha_eff_deg;
    // A flow straight along the body's up axis (a level jet dropping at near-zero forward speed) or its right
    // axis leaves one of these directions with no length: that force is then left out (normalising it gave NaN,
    // which spread to the whole aircraft state on the next tick).
    Vector3D dirLift(0.0f, -this->vz, this->vy); // perpendiculaire a la vitesse, plan vertical corps
    if (dirLift.y * dirLift.y + dirLift.z * dirLift.z > 1e-6f) {
        dirLift.Normalize();
        this->lift_vector = dirLift * this->lift_force;
    } else {
        this->lift_vector = Vector3D(0.0f, 0.0f, 0.0f);
    }

    float k_side = 0.25f * this->lift_gain * this->dynamic_pressure;
    float sideForce = side_stall ? 0.0f : k_side * this->beta_deg;
    Vector3D dirSide(-this->vz, 0.0f, this->vx); // perpendiculaire a la vitesse, plan horizontal corps
    if (dirSide.x * dirSide.x + dirSide.z * dirSide.z > 1e-6f) {
        dirSide.Normalize();
        this->side_vector = dirSide * sideForce;
    } else {
        this->side_vector = Vector3D(0.0f, 0.0f, 0.0f);
    }

    this->Lmax = this->stall_alpha_deg;
    this->Lmin = -this->stall_alpha_deg;
}

void SCJetpPlane::computeDrag() {
    bool airbrakeOut = this->spoilers > 0;
    bool gearOut = this->wheels != 0;

    // Traînée : Aero_ComputeDragWithFeedback (DATA_MODEL.md §6.2).
    this->Cd = this->induced_drag_k * this->alpha_eff_deg * this->alpha_eff_deg +
               (this->induced_drag_k * 0.125f) * this->beta_deg * this->beta_deg +
               (1.0f + (airbrakeOut ? this->drag_airbrake : 0.0f) + (gearOut ? this->drag_gear : 0.0f)) * this->parasite_drag;

    this->drag_force = this->dynamic_pressure * this->Cd;

    if (this->on_ground) {
        float groundTerm = this->ground_moment_1 + (airbrakeOut ? this->ground_moment_2 : 0.0f);
        float forwardSpeed = -this->vz; // ASM c1 (nez) = -vz local, cf. DATA_MODEL.md §6.2
        if (fabsf(forwardSpeed) < 1.0f) {
            groundTerm *= forwardSpeed;
        }
        // sub_48400 adds the raw 24.8 fields jdyn+3Fh (+43h with the speed brake) to the drag magnitude, which the
        // force sum keeps in units of 256 N: read in the running original (GOG 5401:078C, MISN-1A F-16 at full
        // throttle on the runway) the drag vector is 34.1 units = 8.7 kN against a thrust of 544.7 units =
        // 139.4 kN, so the rolling drag is ground_moment * 256 newtons
        this->drag_force += groundTerm * 256.0f;
    }

    float V = sqrtf(this->vx * this->vx + this->vy * this->vy + this->vz * this->vz);
    if (V > 0.01f) {
        Vector3D dirDrag(this->vx / V, this->vy / V, this->vz / V);
        this->drag_vector = dirDrag * (-this->drag_force);
    } else {
        this->drag_vector = Vector3D(0.0f, 0.0f, 0.0f);
    }
}

void SCJetpPlane::updateForces() {
    if (this->ejected || this->wreck_flight) {
        // GOG 5401:0631 (sub_48639 in the listing): once the pilot is out (flight +96h bit 5, listing +75h) the thrust
        // (42e0:0af6 / sub_477F0) and aero (5401:0142 / sub_4812B) vectors are zero: the empty jet falls under drag
        // and gravity only
        this->thrust_vector = Vector3D(0.0f, 0.0f, 0.0f);
        this->lift_vector = Vector3D(0.0f, 0.0f, 0.0f);
        this->side_vector = Vector3D(0.0f, 0.0f, 0.0f);
    }
    this->acceleration.x = this->lift_vector.x + this->side_vector.x + this->drag_vector.x + this->thrust_vector.x;
    this->acceleration.y = this->lift_vector.y + this->side_vector.y + this->drag_vector.y + this->thrust_vector.y;
    this->acceleration.z = this->lift_vector.z + this->side_vector.z + this->drag_vector.z + this->thrust_vector.z;
    // debug: SC_FORCELOG=NAME prints that aircraft's force terms every tick, in kN, as scripts/dosbox_x/force_all.py
    // reads the original's (GOG 5401:0712)
    static const char *force_log = std::getenv("SC_FORCELOG");
    // (NAME#ID picks one of several aircraft with the same name)
    if (force_log != nullptr && this->pilot != nullptr &&
        (this->pilot->actor_name == force_log ||
         this->pilot->actor_name + "#" + std::to_string(this->pilot->actor_id) == force_log)) {
        printf("FORCE %s#%d notch %.1f q %.0f alpha %.2f eff %.2f | thrust %.1f lift %.1f drag %.1f Cd %.3f | speed %.1f "
               "alt %.0f mass %.0f | elev %.2f cmd %.2f roll %.1f rate %.1f max %.1f | beta %.2f side %.1f rudder %d yaw_rate %.1f pitch_rate %.2f\n",
               this->pilot->actor_name.c_str(), this->pilot->actor_id, this->thrust / 10.0f, this->dynamic_pressure,
               this->alpha_deg, this->alpha_eff_deg, this->thrust_force / 1000.0f, this->lift_force / 1000.0f,
               this->drag_force / 1000.0f, this->Cd, sqrtf(this->vx * this->vx + this->vy * this->vy + this->vz * this->vz),
               this->y, this->mass_kg, this->elevator, this->alpha_command_deg, this->roll / 10.0f, this->roll_speed,
               this->maxRollRate(), this->beta_deg, this->side_vector.Length() * (this->beta_deg < 0.0f ? -1.0f : 1.0f) / 1000.0f,
               (int) this->rudder, (float) this->yaw_speed, (float) this->pitch_speed);
    }
}

void SCJetpPlane::updateAcceleration() {
    this->acceleration.x *= this->inverse_mass;
    this->acceleration.y *= this->inverse_mass;
    this->acceleration.z *= this->inverse_mass;

    // Gravite (monde) projetee en repere corps via ptw (deja reconstruite pour ce tic par
    // updatePosition(), qui s'execute avant dans Simulate() - simple lecture immediate, pas un
    // etat qu'on relit d'un tic sur l'autre), ajoutee APRES la division par la masse
    // (Aero_SumLinearForces_48639).
    this->gravity_vector = Vector3D(
        -this->ptw.v[0][1] * this->gravity,
        -this->ptw.v[1][1] * this->gravity,
        -this->ptw.v[2][1] * this->gravity
    );
    this->acceleration.x += this->gravity_vector.x;
    this->acceleration.y += this->gravity_vector.y;
    this->acceleration.z += this->gravity_vector.z;
}

void SCJetpPlane::updateVelocity() {
    float dt = GameTimer::getInstance().getDeltaTime();
    if (dt <= 0.0f)
        dt = 1.0f / 30.0f;

    // this->acceleration est en repere CORPS a ce stade. Contrainte sol appliquee dans ce repere,
    // comme dans PhysicsTicks (projection de la vitesse hors du plan sol).
    if (this->on_ground && this->status > MEXPLODE) {
        this->acceleration.x = 0.0f;
        float sinPitch = sinf(tenthOfDegreeToRad(this->pitch));
        float cosPitch = cosf(tenthOfDegreeToRad(this->pitch));
        if (cosPitch == 0.0f) {
            cosPitch = 0.0001f;
        }
        float floorVy = this->vz * sinPitch / cosPitch;
        if (this->vy + this->acceleration.y * dt < floorVy) {
            this->acceleration.y = (floorVy - this->vy) / dt;
        }
    }

    // Transform corps->monde pour la partie LINEAIRE (Physics_IntegratePosition, seg101).
    // IMPORTANT : on utilise EXACTEMENT la meme matrice `ptw` que updatePosition() pour le
    // transform inverse monde->corps. Reconstruire une matrice depuis les angles d'Euler
    // re-derives ferait diverger les deux transforms (la re-derivation n'est pas l'inverse exact
    // de la composition incrementale) -> l'aller-retour corps<->monde ne serait plus l'identite
    // -> vitesse qui s'emballe, traînee et G delirants (bug constate le 2026-09-05).
    Matrix rot = this->ptw;
    rot.v[3][0] = rot.v[3][1] = rot.v[3][2] = 0.0f; // partie rotation seule
    Vector3D worldAccel = this->acceleration.transformPoint(rot);
    this->velocity += worldAccel * dt;
}

void SCJetpPlane::updatePosition() {
    // ORIENTATION = matrice persistante tournee par petits increments (mecanisme ASM decode le
    // 2026-09-05, voir DATA_MODEL.md §PhysicsTicks / known_functions.json) :
    //   WorldObject_ComposeOrientation3Angles_3CAE3 (methode vtable des objets du monde, famille
    //   ~18 vtables) -> Matrix_BuildFullOrientation_575B2(objet+0x2C, &aX, &aY, &aZ)
    //     -> Matrix_BuildAxisX/Y/Z_56EC3 : chacun applique une rotation d'axe INCREMENTALE EN PLACE
    //        sur les lignes de la matrice d'orientation PERSISTANTE (rotation standard :
    //        ligne0' = c*ligne0 - s*ligne2, ligne2' = c*ligne2 + s*ligne0), sans reconstruction,
    //        no-op si |angle| < 0x38 brut = 56/256 = 0.21875 deg. L'integration est faite par
    //        WorldObject_IntegrateBodyMotion_3D31D (methode +0x14), qui fait aussi position += v*dt.
    // Les 3 angles sont les INCREMENTS = vitesses angulaires physique * dt. Il n'y a donc PAS
    // d'accumulateur d'angle d'Euler cote jeu d'origine : l'etat d'orientation vit uniquement dans
    // la matrice. `pitch`/`yaw`/`roll` (SCPlane) sont ici RE-DERIVES de la matrice a chaque tic pour
    // le reste du moteur (HUD, rendu) ; ils ne sont l'entree que lorsqu'ils sont ecrits de
    // l'exterieur (heading de spawn) - detecte plus bas.
    float dt = GameTimer::getInstance().getDeltaTime();

    this->last_px = this->x;
    this->last_py = this->y;
    this->last_pz = this->z;

    // --- Re-seed de la position si x/y/z ont ete ecrits de l'exterieur (autopilote, teleport,
    //     "set altitude", spawn...) ou au 1er tic. `position` (Vector3D) est l'etat maitre de
    //     l'integration ; on la resynchronise depuis x/y/z quand ils divergent. ---
    if (!this->position_seeded || this->x != this->m_seed_x || this->y != this->m_seed_y ||
        this->z != this->m_seed_z) {
        this->position = Vector3D(this->x, this->y, this->z);
        this->position_seeded = true;
    }

    // --- Integration lineaire (Physics_IntegratePosition) ---
    this->position += this->velocity * dt;

    // --- Re-seed de la matrice si un angle a ete ecrit de l'exterieur (spawn : heading) ou au 1er tic ---
    bool eulerDirty = !this->orientation_seeded || this->pitch != this->m_seed_pitch || this->yaw != this->m_seed_yaw || this->roll != this->m_seed_roll;
    if (eulerDirty) {
        Matrix seed;
        seed.Identity();
        seed.rotateM(tenthOfDegreeToRad(this->yaw), 0, 1, 0);
        seed.rotateM(tenthOfDegreeToRad(this->pitch), 1, 0, 0);
        seed.rotateM(tenthOfDegreeToRad(this->roll), 0, 0, 1);
        this->ptw = seed;
        this->orientation_seeded = true;
    }

    // --- Composition INCREMENTALE en repere avion (Matrix_BuildFullOrientation_575B2 : X puis Y puis Z) ---
    // pitch_speed/yaw_speed/roll_speed sont en deg/s (issus du servo aero, processInput). L'increment
    // de rotation de ce tic = vitesse_angulaire * dt, converti en radians. PAS de *10 : ce facteur
    // venait de l'ancien accumulateur d'Euler en dixiemes de degre, il n'a plus lieu d'etre ici.
    float dPitch = degreeToRad(this->pitch_speed * dt);
    float dYaw = degreeToRad(this->yaw_speed * dt);
    float dRoll = degreeToRad(this->roll_speed * dt);
    // NB : le seuil "0x38" (0.21875 deg) de Matrix_BuildAxis*_56EC3 est une micro-optim ASM
    // "skip si negligeable", calibree pour le tick DOS a taux fixe (~15-30 Hz). A framerate
    // variable/eleve, l'increment par tic passe sous ce seuil et l'avion ne tournerait jamais :
    // on ne le reproduit PAS ici.
    if (this->usesGogRotation()) {
        // GOG turns the attitude once a frame with its fixed-point rotation (gogRotate): the angles of the remake's
        // ticks are summed until one original frame has passed
        this->gog_acc_pitch += this->pitch_speed * dt;
        this->gog_acc_roll += this->roll_speed * dt;
        this->gog_acc_yaw += this->yaw_speed * dt;
        this->gog_acc_time += dt;
        // The time over a frame is carried into the next one, so the turns come 22.5 times a game second as GOG's
        // frames do (here 7 ticks in 8). Resetting it to 0 turned the attitude only every other 10/256 s tick
        // (12.8 a second): the AI's bank hold then read a bank one tick old every other tick and overshot, so
        // MISN-5C's Mirage hunted its bank for seconds where GOG's settles on the third swing (GAPS item 25).
        // debug: SC_GOG_FRAME=SECONDS sets the frame length instead (the original under the DOSBox-X debugger steps
        // 10/256 s = 0.039 at 30 frames a second; GAPS item 46 used it to show MISN-15A's attack is a chaotic fork)
        static const char *frame_env = std::getenv("SC_GOG_FRAME");
        const float original_frame = frame_env != nullptr ? (float) atof(frame_env) : GameTimer::ORIGINAL_CLOCK_RATE / ORIGINAL_FPS;
        if (this->gog_acc_time >= original_frame) {
            this->gogRotate(this->gog_acc_pitch, this->gog_acc_roll, this->gog_acc_yaw);
            this->gog_acc_pitch = this->gog_acc_roll = this->gog_acc_yaw = 0.0f;
            this->gog_acc_time -= original_frame;
        }
    } else {
        if (dPitch != 0.0f) {
            this->ptw.rotateM(dPitch, 1, 0, 0);
        }
        if (dYaw != 0.0f) {
            this->ptw.rotateM(dYaw, 0, 1, 0);
        }
        if (dRoll != 0.0f) {
            this->ptw.rotateM(dRoll, 0, 0, 1);
        }
    }
    this->hitShake(dt);

    // --- Re-derivation des angles d'Euler depuis la matrice, pour le reste du moteur ---
    // Convention de build : R = Rz(roll) * Rx(pitch) * Ry(yaw) (ordre des rotateM ci-dessus).
    // Lignes de ptw = axes locaux X/Y/Z exprimes en monde (convention vecteur-ligne de Vector3D).
    Matrix &m = this->ptw;
    float sinPitch = (std::clamp)(-m.v[2][1], -1.0f, 1.0f);
    float newPitchDeg = radToDegree(asinf(sinPitch));
    float newYawDeg = radToDegree(atan2f(m.v[2][0], m.v[2][2]));
    float newRollDeg = radToDegree(atan2f(m.v[0][1], m.v[1][1]));

    this->m_old_pitch = this->pitch;
    this->m_old_yaw = this->yaw;
    this->pitch = newPitchDeg * 10.0f;
    this->yaw = norm3600(newYawDeg * 10.0f);
    this->roll = norm3600(newRollDeg * 10.0f);
    this->m_pitch_var = this->pitch - this->m_old_pitch;
    this->m_yaw_var = this->yaw - this->m_old_yaw;
    this->m_seed_pitch = this->pitch;
    this->m_seed_yaw = this->yaw;
    this->m_seed_roll = this->roll;

    // --- Sorties derivees pour le reste du moteur ---
    this->x = this->position.x;
    this->y = this->position.y;
    this->z = this->position.z;
    this->m_seed_x = this->x;   // memorise pour detecter une ecriture externe au prochain tic
    this->m_seed_y = this->y;
    this->m_seed_z = this->z;
    this->groundlevel = this->area->getY(this->x, this->z);

    this->ptw.SetTranslation(this->x, this->y, this->z);
    this->forward = Vector3D(-this->ptw.v[2][0], -this->ptw.v[2][1], -this->ptw.v[2][2]);

    Matrix worldToBody = this->ptw;
    worldToBody.v[3][0] = worldToBody.v[3][1] = worldToBody.v[3][2] = 0.0f;
    worldToBody.Transpose();
    Vector3D bodyVelocity = this->velocity.transformPoint(worldToBody);
    this->vx = bodyVelocity.x;
    this->vy = bodyVelocity.y;
    this->vz = bodyVelocity.z;

    // Meme convention que SCJdynPlane (lue par le pipper du canon) : rotation par tick, lissee.
    const float alpha = 0.1f;
    Vector3D rawAngularVelocity(-dPitch, -dYaw, -dRoll);
    this->angular_velocity = rawAngularVelocity * alpha + this->angular_velocity * (1.0f - alpha);
}

namespace {

// GOG's sine and cosine (6415:004f / 6415:0093) of a 24.8 angle in degrees, 24.8 results: a byte table of
// floor(256 cos) in quarter degrees (live load+67B7h; entry 240 is 127, 0 reads 256), indexed by the angle >> 6, so
// a negative angle rounds away from zero
int32_t gogCosTable(int index) {
    static int32_t table[361];
    static bool built = false;
    if (!built) {
        for (int i = 0; i <= 360; i++) {
            double v = std::floor(256.0 * std::cos(i / 4.0 * 3.14159265358979323846 / 180.0) - 1e-9);
            table[i] = (int32_t) (std::min)(255.0, (std::max)(0.0, v));
        }
        built = true;
    }
    return index == 0 ? 256 : table[index];
}

int32_t gogSin(int32_t raw) {
    int32_t b = raw >> 6;
    if (b < 0) {
        b += 0x5A0;
    }
    bool negative = false;
    int32_t index;
    if (b < 360) {
        index = 360 - b;
    } else if (b < 720) {
        index = b - 360;
    } else if (b < 1080) {
        negative = true;
        index = 1080 - b;
    } else {
        negative = true;
        index = b - 1080;
    }
    int32_t v = gogCosTable((std::clamp)(index, 0, 360));
    return negative ? -v : v;
}

int32_t gogCos(int32_t raw) {
    int32_t b = raw >> 6;
    if (b < 0) {
        b = -b;
    }
    bool negative = false;
    if (b >= 360) {
        negative = true;
        b -= 720;
        if (b < 0) {
            b = -b;
        } else if (b >= 360) {
            negative = false;
            b = -(b - 720);
        }
    }
    int32_t v = gogCosTable((std::clamp)(b, 0, 360));
    return negative ? -v : v;
}

int32_t gogMul(int32_t a, int32_t b) {  // imul + shrd 8: the product of two 24.8 values, floored
    return (int32_t) (((int64_t) a * (int64_t) b) >> 8);
}

void gogCross(const int32_t a[3], const int32_t b[3], int32_t out[3]) {  // 611e:0230
    int32_t r[3] = {gogMul(a[1], b[2]) - gogMul(a[2], b[1]), gogMul(a[2], b[0]) - gogMul(a[0], b[2]),
                    gogMul(a[0], b[1]) - gogMul(a[1], b[0])};
    out[0] = r[0];
    out[1] = r[1];
    out[2] = r[2];
}

void gogNormalize(int32_t v[3]) {  // 611e:0aec: v x 256 / |v|, idiv (toward zero)
    double len = std::sqrt((double) v[0] * v[0] + (double) v[1] * v[1] + (double) v[2] * v[2]);
    if (len <= 0.0) {
        return;
    }
    for (int k = 0; k < 3; k++) {
        v[k] = (int32_t) ((double) v[k] * 256.0 / len);
    }
}

// One axis of 611e:1fad: a' = c a + s b, b' = c b - s a_old (products floored), skipped under 0x38 (0.22 deg)
bool gogTurnRows(int32_t a[3], int32_t b[3], int32_t raw) {
    if (std::abs(raw) < 0x38) {
        return false;
    }
    int32_t c = gogCos(raw);
    int32_t s = gogSin(raw);
    for (int k = 0; k < 3; k++) {
        int32_t oa = a[k];
        int32_t ob = b[k];
        a[k] = gogMul(oa, c) + gogMul(ob, s);
        b[k] = gogMul(ob, c) - gogMul(oa, s);
    }
    return true;
}

}  // namespace

bool SCJetpPlane::usesGogRotation() const {
    static const char *mode = std::getenv("SC_GOG_ROTATION");
    if (mode != nullptr && mode[0] == '0') {
        return false;
    }
    return this->pilot != nullptr && this->pilot->actor_name != "PLAYER";
}

// GOG's attitude step (4000:7eb5 .. 8014, the object's +30h method 4741:01dd -> 611e:1fad): rows span / nose / up in
// 24.8 integers, turned about the span (pitch), the nose (roll) then the up axis (yaw) by GOG's table sine and
// cosine with floored products; after each turn past 0x38 the two other rows are rebuilt by cross products from the
// kept one (pitch 611e:2714 keeps the span, roll 2795 the nose, yaw 281a the up row) and all three normalised. At
// about 1 deg a frame the floors lose a large, attitude-dependent part of the turn: the MISN-5B MiG-21 pitching at
// 28-31 deg/s turns its nose 0.5 deg a frame instead of 1.2 (out/m5b/servo2.txt, rot_test).
// The remake's axes map to GOG's world as (x, -z, y); span = row 0, up = row 1, nose = -row 2. Remake angles have
// GOG's sign for pitch and yaw (Matrix::rotateM) and the opposite one for roll.
void SCJetpPlane::gogRotate(float pitch_deg, float roll_deg, float yaw_deg) {
    Matrix &m = this->ptw;
    auto toGog = [](float x, float y, float z, int32_t out[3]) {
        out[0] = (int32_t) lroundf(x * 256.0f);
        out[1] = (int32_t) lroundf(-z * 256.0f);
        out[2] = (int32_t) lroundf(y * 256.0f);
    };
    bool outside = !this->gog_rows_seeded;
    for (int r = 0; r < 3 && !outside; r++) {
        for (int c = 0; c < 3; c++) {
            if (fabsf(m.v[r][c] - this->gog_written[r][c]) > 1e-4f) {
                outside = true;
                break;
            }
        }
    }
    int32_t (&g)[3][3] = this->gog_rows;
    if (outside) {
        toGog(m.v[0][0], m.v[0][1], m.v[0][2], g[0]);
        toGog(-m.v[2][0], -m.v[2][1], -m.v[2][2], g[1]);
        toGog(m.v[1][0], m.v[1][1], m.v[1][2], g[2]);
        this->gog_rows_seeded = true;
    }
    int32_t *span = g[0];
    int32_t *nose = g[1];
    int32_t *up = g[2];
    int32_t raw_pitch = (int32_t) std::floor(pitch_deg * 256.0f);
    int32_t raw_roll = (int32_t) std::floor(-roll_deg * 256.0f);
    int32_t raw_yaw = (int32_t) std::floor(yaw_deg * 256.0f);
    // pitch (611e:1fe6 then 2714): nose = c nose + s up, up = c up - s nose; up = span x nose, nose = up x span
    if (gogTurnRows(nose, up, raw_pitch)) {
        gogCross(span, nose, up);
        gogCross(up, span, nose);
        gogNormalize(span);
        gogNormalize(nose);
        gogNormalize(up);
    }
    // roll (21ee then 2795): span = c span - s up, up = c up + s span; up = span x nose, span = nose x up
    if (gogTurnRows(up, span, raw_roll)) {
        gogCross(span, nose, up);
        gogCross(nose, up, span);
        gogNormalize(span);
        gogNormalize(nose);
        gogNormalize(up);
    }
    // yaw (23eb then 281a): span = c span + s nose, nose = c nose - s span; span = nose x up, nose = up x span
    if (gogTurnRows(span, nose, raw_yaw)) {
        gogCross(nose, up, span);
        gogCross(up, span, nose);
        gogNormalize(span);
        gogNormalize(nose);
        gogNormalize(up);
    }
    // back to the remake's rows, normalised (its transforms take the matrix as orthonormal)
    auto fromGog = [](const int32_t in[3], float sign, float out[3]) {
        float x = in[0] / 256.0f, y = in[2] / 256.0f, z = -in[1] / 256.0f;
        float n = sqrtf(x * x + y * y + z * z);
        if (n < 1e-6f) {
            n = 1.0f;
        }
        out[0] = sign * x / n;
        out[1] = sign * y / n;
        out[2] = sign * z / n;
    };
    float rows[3][3];
    fromGog(span, 1.0f, rows[0]);
    fromGog(up, 1.0f, rows[1]);
    fromGog(nose, -1.0f, rows[2]);
    for (int r = 0; r < 3; r++) {
        for (int c = 0; c < 3; c++) {
            m.v[r][c] = rows[r][c];
            this->gog_written[r][c] = rows[r][c];
        }
    }
}

void SCJetpPlane::processInput() {
    float dt = GameTimer::getInstance().getDeltaTime();
    
    // control_stick_x/y = offset en pixels, pleine deflexion = hauteur/largeur d'ecran / 2.5
    // (souris, SCStrike.cpp L1496/1500) ou +/-150 / +/-200 (clavier). L'ASM travaille avec un
    // manche normalise +/-1.0 (24.8 : [ctrl+0x1F] pleine butee +/-16.0, puis /16). On normalise
    // donc sur la MEME reference que la souris (hauteur/2.5 ~ hauteur/2 cote Remi) et on borne
    // +/-1 pour que le clavier (150) reste utilisable meme s'il sature un peu tot.
    float refY = 150.0f, refX = 200.0f;
    
    RSScreen &scr = RSScreen::instance();
    if (scr.height > 2) {
        refY = scr.height / 2.0f;
    }
    if (scr.width > 2) {
        refX = scr.width / 2.0f;
    }
    
    this->elevator = (std::clamp)(-(this->control_stick_y / refY), -1.0f, 1.0f);
    this->rollers = (std::clamp)(-(this->control_stick_x / refX), -1.0f, 1.0f);
    if (this->stick_normalized) {
        this->elevator = (std::clamp)(-this->stick_norm_y, -1.0f, 1.0f);
        this->rollers = (std::clamp)(-this->stick_norm_x, -1.0f, 1.0f);
    }
    // a rotation rebuilds the orientation frame with a unit nose (see SCPlane::frame_nose_scale)
    if (this->elevator != 0.0f || this->rollers != 0.0f) {
        this->frame_nose_scale = 1.0f;
    }

    float V = sqrtf(this->vx * this->vx + this->vy * this->vy + this->vz * this->vz);

    // q = pression dynamique (Aero_DynamicPressure). q' = q * stability_gain / 100 (servo).
    float q = this->dynamic_pressure;
    float qServo = q * this->stability_gain / 100.0f;
    if (qServo < 0.0f) {
        qServo = 0.0f;
    }

    // TANGAGE et LACET : l'ASM (Aero_ComputeAoACommand_48862) ne gate PAS sur on_ground -
    // seulement sur flags_75.bit5 ou q trop faible (pas d'air). Il FAUT l'autorite de tangage au
    // sol pour cabrer au decollage. Le seul gate est "assez de pression dynamique".
    bool ctrlLive = (q > 1.0f);
    // Flight +96h bit 5 (a wreck, an empty jet): GOG 5401:0855 (sub_48862 loc_488C3) stores a zero angle-of-attack
    // command (+16h) and 5401:0e71 a zero sideslip command (+1Ah). The servos still run, so the nose weathervanes
    // into the airflow (alpha and beta to 0) and the wreck keeps only its parasite drag: the original's Learjet
    // wreck keeps 140-185 m/s (wreck_track.py). With the servos off the remake's wreck held its attitude, alpha and
    // beta grew to the stall and the induced drag held it to ~35 m/s.
    bool unpiloted = this->wreck_flight || this->ejected;
    // ROULIS : Aero_ComputeControlFlags75Bit5C gate sur vitesse (V <= 0x2800/256 = 40 -> roulis nul)
    // ET pas d'autorite au sol.
    bool rollLive = (!this->on_ground && V > 40.0f);

    // ===================================================================================
    // TANGAGE : Aero_ComputeAoACommand_48862 (consigne d'alpha) + Aero_ComputeForcesMain (servo)
    // Transcription fidele du seg103 L1155-1529 + seg102.
    // Echelle manche : l'ASM fait `loadDemand = MAX_G * [ctrl+0x1F] / 16`. `[ctrl+0x1F]` est un
    // 24.8 fixe de pleine butee +/-16.0 (le code lit sa partie entiere par `sar eax,8`). Le `/16`
    // ramene donc le manche a +/-1.0 -> avec `elevator` deja normalise +/-1 ici, le `/16` ET
    // l'echelle manche s'annulent : loadDemand = MAX_G * elevator.
    // Signe : `elevator` < 0 quand on tire le manche -> demande de charge > 0 -> on utilise -elevator.
    // ===================================================================================
    float loadGain = this->pitch_load_gain;          // MAX_G (jdyn[0x67], octet brut = G)
    if (this->elevator > 0.0f) {                        // pousser (nez bas) : autorite /3 (ASM : var_E < 0)
        loadGain /= 3.0f;
    }
    float loadDemand = -this->elevator * loadGain;    // -elevator : tirer -> demande positive

    // var_30 = cos(tangage du nez) ; signe inverse si sur le dos.
    float bankTerm = cosf(tenthOfDegreeToRad(this->pitch));
    if (this->ptw.v[1][1] < 0.0f) {
        bankTerm = -bankTerm;
    }

    float var38 = loadDemand + bankTerm;

    // incidencePerG = ((mass / q) / lift_gain) * 1.5 * g   (ASM : *0x180=1.5, *dword_6FFD7=g, puis neg)
    float incidencePerG = 0.0f;
    if (q > 0.0f && this->lift_gain != 0.0f) {
        incidencePerG = ((this->mass_kg / q) / this->lift_gain) * 1.5f * G_SI;
    }
    float baseline = -this->wing_incidence_deg;
    if (this->flaps > 0) {
        baseline -= this->flap_lift_increment_deg;
    }

    float boundA = 0.0f, boundB = 0.0f;
    if (var38 != 0.0f) {
        boundA = var38 * incidencePerG;      // ASM : var_2C = var_38 * incidencePerG (si var_38 != 0)
        boundB = bankTerm * incidencePerG;   // ASM : var_28 = var_30 * incidencePerG
    }
    boundA += baseline;                       // ASM loc_48B36 : var_2C += var_22 ; var_28 += var_22
    boundB += baseline;

    // ASM loc_48967..loc_48B42 (seg103 L1284-1518), retrace ligne par ligne.
    // var_1A NE part PAS de 0 : quand flags_75.bit4 est pose (defaut de A5620 = bit4|bit7) et
    // que l'avion est en vol, var_1A = alpha courant. C'est ca qui
    // rend le manche neutre STABLE : boundA==boundB en neutre -> le clamp laisse var_1A = alpha
    // -> err = alpha - alpha = 0 -> aucune action. (Avec var_1A=0 comme avant, err = -alpha ->
    // le servo poussait alpha vers 0 -> alpha_eff = calage_aile -> ~2.2G sans manche.)
    // Negative alpha is held as alpha x |cos(bank)| (sub_48862 loc_48967; GOG 5401:0812): sub_57C67 is the bank angle
    // read from the orientation matrix (mirrored past 90 deg inverted), sub_5483F its cosine.
    float pitchCommandDeg = 0.0f;
    if (!this->on_ground && !this->wing_stall) {
        pitchCommandDeg = this->alpha_deg;
        if (pitchCommandDeg < 0.0f) {
            pitchCommandDeg *= fabsf(cosf(tenthOfDegreeToRad(this->roll)));
        }
    }
    // Clamp loc_48B42 : ramene var_1A vers boundA SAUF si var_1A est deja dans l'intervalle
    // [0..boundB] (borne = boundA sinon boundB selon les tests jle/jg/jge exacts).
    
    float v = pitchCommandDeg;
    bool keep;
    if (v <= boundB) {
        keep = (boundA >= v) && (boundA <= boundB);
    } else {
        keep = (boundA <= v) && (boundA >= boundB);
    }
    if (!keep) {
        pitchCommandDeg = boundA;
    }
    
    // clamp final +/- pitch_stick_gain (jdyn[0x65])
    pitchCommandDeg = (std::clamp)(pitchCommandDeg, -this->pitch_stick_gain * this->g_elevator, this->pitch_stick_gain * this->g_elevator);
    if (unpiloted) {
        pitchCommandDeg = 0.0f;
    }
    this->alpha_command_deg = pitchCommandDeg;

    // --- Servo Aero_ComputeForcesMain (seg102) + Physics_IntegrateSecondaryPosition ---
    // Relu octet-pres (seg102 L2440-2652, seg112 L999-1045) :
    //   target = +/- min( 2*sqrt(q'*|err|) , K*|err| )         K = dword_70454 = ORIGINAL_FPS
    //   accel  = clamp( (target - rate) * K , +/- 3*q' )       [deg/s^2]
    //   rate  += accel * dt

    float errPitch = pitchCommandDeg - this->alpha_deg;
    float targetPitchRate = 0.0f;
    if (ctrlLive && fabsf(errPitch) >= ATTITUDE_DEAD_ZONE_DEG) {
        float sqrtLaw = 2.0f * sqrtf(qServo * fabsf(errPitch));
        targetPitchRate = copysignf((std::min)(sqrtLaw, ORIGINAL_FPS * fabsf(errPitch)), errPitch);
    }
    float servoStep = (std::min)(ORIGINAL_FPS * dt, 1.0f);
    float maxPitchAccel = 3.0f * qServo * dt;   // 3*q' [deg/s^2] integre sur dt
    this->pitch_speed += (std::clamp)((targetPitchRate - this->pitch_speed) * servoStep, -maxPitchAccel, maxPitchAccel);
    this->pitch_speed = (std::clamp)(this->pitch_speed, -this->max_turn_rate_dps, this->max_turn_rate_dps);

    
    float horizontalSpeed = sqrtf(this->velocity.x * this->velocity.x + this->velocity.z * this->velocity.z);
    float gammaDeg = RAD2DEG_57_29 * atan2f(this->velocity.y, horizontalSpeed);
    // ===================================================================================
    // LACET : servo fidele Aero_ComputeForcesMain, err = consigne_palonnier - beta.
    //   - consigne (Aero_ResetAccumulatorFlags75Bit5) = (yaw_authority) * (palonnier/16), PAS de beta.
    //     L'ASM normalise le palonnier a +/-1 (var_4/16, pleine butee 24.8 = +/-16). Ici this->rudder
    //     est en plage +/-10 (clavier, SCStrike.cpp:992) -> on divise par la meme pleine butee.
    //   - beta (Aero_FlowAngle_Sideslip_46AB5) = -Ca * v_corps.c0 / |v| = -Ca * vx / V. C'EST
    //     dans l'ASM : c'est la stabilite de girouette (ramene le derapage vers 0).
    // Signe : le monde ASM est Z-up, le port Y-up avec c1/c2 echanges -> le sens de la rotation
    // de lacet est inverse. On NEGATE la sortie du servo pour retablir la chiralite (sinon
    // beta<0 -> nez tourne du mauvais cote -> derapage amplifie -> vrille divergente).
    // ===================================================================================
    float yawCommandDeg = unpiloted ? 0.0f : (this->rudder / 10.0f) * this->yaw_authority * this->g_rudder;
    float errYaw = yawCommandDeg - this->beta_deg;
    float targetYawRate = 0.0f;
    if (ctrlLive && fabsf(errYaw) >= ATTITUDE_DEAD_ZONE_DEG) {
        float sqrtLaw = 2.0f * sqrtf(qServo * fabsf(errYaw));
        targetYawRate = copysignf((std::min)(sqrtLaw, ORIGINAL_FPS * fabsf(errYaw)), errYaw);
    }
    targetYawRate = -targetYawRate;   // chiralite Z-up (ASM) -> Y-up (port)
    float maxYawAccel = 3.0f * qServo * dt;
    this->yaw_speed += (std::clamp)((targetYawRate - this->yaw_speed) * servoStep, -maxYawAccel, maxYawAccel);
    this->yaw_speed = (std::clamp)(this->yaw_speed, -this->max_turn_rate_dps, this->max_turn_rate_dps);
    if (this->on_ground && V < 40.0f) {
        this->yaw_speed = this->rollers * V / 4.0f;
    } else if (this->on_ground) {
        this->yaw_speed = 0.0f;
    }

    // ===================================================================================
    // ROULIS : Aero_ComputeControlFlags75Bit5C - loi directe manche, pas de couplage.
    // ===================================================================================
    float rollRateMax = this->maxRollRate() * this->g_aileron;
    float rollRateTarget = 0.0f;
    if (this->wreck_flight) {
        // GOG 5401:0be2 with +96h bit 5: r = (+98h) - 80h, target r x (+92h) >> 8; the demand steps from the current
        // rate (+8) by r, not past the target, and skips the 40 m/s gate. +92h is taken as maxRollRate() (the
        // normal path's limit is +92h x aileron gain) and +8 as deg/s in 24.8 (r / 256 deg/s), not checked live.
        // An ejection sets the same bit but not +98h; its roll is left as it was.
        float r = (float) (this->wreck_roll_byte - 0x80);
        float target = r * this->maxRollRate() / 256.0f;
        float current = (float) this->roll_speed;
        float stepped = current + r / 256.0f;
        rollRateTarget = current;
        if (target > current) {
            rollRateTarget = (std::min)(stepped, target);
        } else if (target < current) {
            rollRateTarget = (std::max)(stepped, target);
        }
    } else if (rollLive) {
        rollRateTarget = this->rollers * rollRateMax;
    }
    rollRateTarget = (std::clamp)(rollRateTarget, -rollRateMax, rollRateMax);

    float maxRollDelta = this->rate_limit_dps * dt;
    this->roll_speed += (std::clamp)(rollRateTarget - (float)this->roll_speed, -maxRollDelta, maxRollDelta);

    if (this->on_ground) {
        this->roll_speed = 0;
    }

    this->elevation_speedf = this->pitch_speed;
    this->azimuth_speedf = this->yaw_speed;
}

void SCJetpPlane::updateSpeedOfSound() {
    // The original's HUD Mach (GOG 1fa9, cockpit state +58h; shown by 231c:0421 as "%sM", capped 9.9): speed over a
    // speed of sound 343 - (343 - 296) x altitude / 11000 (DS:3268 = 343.0, read in the running game), with no floor
    // above 11 km. It feeds only the HUD.
    this->sos = 343.0f - (343.0f - 296.0f) * this->y / 11000.0f;
    float V = sqrtf(this->vx * this->vx + this->vy * this->vy + this->vz * this->vz);
    this->mach = (this->sos > 0.0f) ? (V / this->sos) : 0.0f;
}

// The original's detailed terrain patches (TERRAIN vtable slot 4, loc_3781E -> sub_3756E -> sub_32A6E): each camera
// that draws the terrain owns one patch, at most 4. The patch level is the first TERA/BLOX/ELEV record whose limit
// (+0Ah, 6000) is not under dword_72540, which nothing writes, so always the first record: 15 x 15 vertices 1000 units
// apart. The patch is aligned on that grid: the camera's vertex, floor(x / 1000), minus/plus 7 vertices, a 14000-unit
// square. The bounds test sub_32F55 is strict on all four sides.
static bool inTerrainPatch(float x, float z, float camera_x, float camera_z) {
    const float tile = 1000.0f;
    const float half = 7.0f;
    float cx = floorf(camera_x / tile);
    float cz = floorf(camera_z / tile);
    return x > (cx - half) * tile && x < (cx + half) * tile && z > (cz - half) * tile && z < (cz + half) * tile;
}

bool SCJetpPlane::terrainContact() {
    // The terrain pass sub_44BD5 reads flag +207h, set only for a point inside one of the patches. Inside: the contact
    // height is the ground plus the gear offset. Outside every patch, an aircraft whose crew is still aboard (+75h
    // bit 5 clear) gets its own height less 35 as contact height, so it never touches the ground there; a destroyed or
    // abandoned one uses the plain ground height and still crashes. The patch follows the view, which is the player's
    // aircraft here.
    if (this->on_ground || this->object == nullptr || this->object->alive == 0)
        return true;
    if (this->pilot == nullptr || this->pilot->mission == nullptr || this->pilot->mission->player == nullptr)
        return true;
    SCPlane *player = this->pilot->mission->player->plane;
    if (player == nullptr || player == this)
        return true;
    return inTerrainPatch(this->x, this->z, player->x, player->z);
}

void SCJetpPlane::checkStatus() {
    if (this->y > 20000.0f)
        this->thrust_force = 0.0f;

    if (this->y <= this->groundlevel + 0.5f && !this->terrainContact()) {
        // outside the patches: no terrain contact, the aircraft stays airborne (see terrainContact)
        this->on_ground = FALSE;
    } else if (this->y > this->groundlevel + 1.0f) {
        if (!this->takeoff) {
            this->takeoff = true;
            this->landed = false;
        }
        if (this->y - this->groundlevel > 300.0f) {
            this->flown_high = true;
        }
        this->on_ground = FALSE;
    } else if (this->y <= this->groundlevel + 0.5f) {
        if (this->object->alive == 0)
            this->status = MEXPLODE;

        bool is_player = this->pilot != nullptr && this->pilot->mission != nullptr &&
                         this->pilot->mission->player != nullptr && this->pilot->mission->player->plane == this;
        // The original's terrain contact (sub_44BD5 terrain pass -> hit handler sub_9D910, "TERRAIN") runs the
        // touchdown test loc_49050 for any aircraft. Only the player's landing also needs the runway byte
        // (byte_6E4D0, set by an RNWY contact); an AI aircraft whose gear holds is landed wherever it touches.
        bool ai_touchdown = !is_player && this->object->entity->jdyn != nullptr;
        // the player's wreck never lands, gear down on a runway or not: its ground contact is the crash below
        // (MISN-12B: the player shot down on the automatic landing's glide path, gear down, came to rest on the
        // runway as "landed" and never crashed). An AI wreck keeps the touchdown test, which fails it as a crash.
        if ((this->isOnRunWay() || ai_touchdown) && (this->object->alive != 0 || !is_player)) {
            bool held_ai = true;
            if (!this->on_ground && !is_player && this->object->entity->jdyn != nullptr) {
                // AI aircraft: the same test as the player's (the original applies it to every aircraft); the AI's
                // gear now stays down until its take-off raises it at 300 m, as in the original
                JDYN *j = this->object->entity->jdyn;
                float roll_deg = this->roll / 10.0f;
                while (roll_deg > 180.0f) roll_deg -= 360.0f;
                while (roll_deg < -180.0f) roll_deg += 360.0f;
                float pitch_deg = radToDegree(asinf((std::clamp)(this->forward.y, -1.0f, 1.0f)));
                Vector3D world_velocity = this->worldVelocity();
                float sink = -world_velocity.y;
                float ground_speed = sqrtf(world_velocity.x * world_velocity.x + world_velocity.z * world_velocity.z);
                held_ai = this->wheels && sink < j->stall_speed_ms && fabsf(roll_deg) < (float) j->max_bank_deg &&
                          pitch_deg < (float) j->pitch_rate_limit_dps && pitch_deg > -(float) j->pitch_margin_deg &&
                          ground_speed < j->max_speed_ms;
                printf("AI TOUCHDOWN %s: gear %d sink %.1f roll %.1f pitch %.1f speed %.1f -> %s\n",
                       this->object->entity->name.c_str(), (int) this->wheels, sink, roll_deg, pitch_deg, ground_speed,
                       held_ai ? "landed" : "crash");
                if (!held_ai && this->nocrash) {
                    // sub_9D910 loc_9DAD7: a failed touchdown sets +73h bit 0, the kill flag: the aircraft is
                    // destroyed there and then (MEXPLODE alone only drops the ground support)
                    this->status = MEXPLODE;
                    this->velocity = Vector3D(0.0f, 0.0f, 0.0f);
                    this->vx = this->vy = this->vz = 0.0f;
                    this->crached = true;
                    this->object->alive = 0;
                }
            } else if (!this->on_ground && is_player && this->object->entity->jdyn != nullptr) {
                // touchdown test of the original flight model (IDA seg103:1110): the gear holds the aircraft only
                // with the gear down, sink rate under JDYN +0x4E, |roll| under +0x56, pitch between -(+0x58) and
                // +0x57 and ground speed under +0x52; otherwise the aircraft is lost
                JDYN *j = this->object->entity->jdyn;
                float roll_deg = this->roll / 10.0f;
                while (roll_deg > 180.0f) roll_deg -= 360.0f;
                while (roll_deg < -180.0f) roll_deg += 360.0f;
                float pitch_deg = radToDegree(asinf((std::clamp)(this->forward.y, -1.0f, 1.0f)));
                Vector3D world_velocity = this->worldVelocity();
                float sink = -world_velocity.y;
                float ground_speed = sqrtf(world_velocity.x * world_velocity.x + world_velocity.z * world_velocity.z);
                bool held = this->wheels && sink < j->stall_speed_ms && fabsf(roll_deg) < (float) j->max_bank_deg &&
                            pitch_deg < (float) j->pitch_rate_limit_dps && pitch_deg > -(float) j->pitch_margin_deg &&
                            ground_speed < j->max_speed_ms;
                printf("TOUCHDOWN: gear %d sink %.1f/%.1f roll %.1f/%d pitch %.1f (-%d..%d) speed %.1f/%.1f -> %s\n",
                       (int) this->wheels, sink, j->stall_speed_ms, roll_deg, j->max_bank_deg, pitch_deg,
                       j->pitch_margin_deg, j->pitch_rate_limit_dps, ground_speed, j->max_speed_ms,
                       held ? "landed" : "crash");
                // option byte (IDA byte_72355): with it set the player's gear always holds
                bool easy = Config::getInstance().getInt("Gameplay", "easy_landings", 0) != 0;
                if (easy) {
                    // the option sets the "supported" flag straight away (seg103:10A0), without the bounce below
                    held = true;
                }
                if (!held && this->nocrash) {
                    this->status = MEXPLODE;
                } else if (held && !easy && sink > j->stall_speed_ms * 0.5f) {
                    // seg103:11B4: a touchdown harder than half the sink limit bounces: the vertical speed is
                    // reflected less a quarter of the limit (F-16, limit 20 m/s: 15 m/s down -> 10 m/s up)
                    this->velocity.y = sink - j->stall_speed_ms * 0.25f;
                    this->y = this->groundlevel + 0.6f;
                    // body-frame copy too, or the ground constraint of the next tick still sees the old sink
                    // and adds its own correction on top of the bounce
                    this->syncKinematicVelocity(0.0f);
                    printf("TOUCHDOWN: bounce, %.1f m/s up\n", this->velocity.y);
                }
            } else if (!this->on_ground) {
                int rating = report_card(-this->climbspeed, this->roll, (int)this->vx, (int)(-this->vz * 1.944f), this->wheels);
                if (this->nocrash) {
                    if (rating == -1) {
                        this->status = MEXPLODE;
                    } else {
                        this->fuel_kg = (std::min)(this->fuel_kg + (float)rating, this->fuel_capacity_kg);
                        this->fuel = (int)this->fuel_kg;
                    }
                }
            } else if (this->nocrash == 0) {
                this->status = MEXPLODE;
            }
            if (fabsf(this->vz) < 5.0f && this->thrust < 20) {
                this->thrust = 0;
                this->vx = this->vy = this->vz = 0.0f;
                if (this->takeoff && this->flown_high)
                    this->landed = true;
            }
        } else {
            this->velocity = Vector3D(0.0f, 0.0f, 0.0f);
            this->vx = this->vy = this->vz = 0.0f;
            this->crached = true;
            this->object->alive = 0;
        }
        this->on_ground = TRUE;
        if (this->status > MEXPLODE) {
            if (this->pitch < 0)
                this->pitch = 0;
            if (this->roll != 0)
                this->roll = 0;
        }
    }

    if (this->fuel_kg <= 0.0f) {
        this->fuel_kg = 0.0f;
        this->fuel = 0;
        this->thrust = 0;
    }
}

void SCJetpPlane::syncKinematicVelocity(float dt) {
    this->vx = this->velocity.x * this->ptw.v[0][0] + this->velocity.y * this->ptw.v[0][1] + this->velocity.z * this->ptw.v[0][2];
    this->vy = this->velocity.x * this->ptw.v[1][0] + this->velocity.y * this->ptw.v[1][1] + this->velocity.z * this->ptw.v[1][2];
    this->vz = this->velocity.x * this->ptw.v[2][0] + this->velocity.y * this->ptw.v[2][1] + this->velocity.z * this->ptw.v[2][2];
}

void SCJetpPlane::onPlaneWreck(const PlaneWreckEvent &event) {
    if (event.plane != this) {
        return;
    }
    // GOG 5401:2e62: +98h = random(100h), +96h |= 20h. Nothing else changes: the wreck keeps its speed and falls
    // under drag and gravity (MISN-2A's Learjet, wreck_track.py: 140-185 m/s until it hits the ground ~20 s later).
    // The remake used to cut the forward speed by 1.5, raise the spoilers and drop the lift, and the wreck sank
    // at ~36 m/s.
    this->kinematic_mode = false;
    this->wreck_flight = true;
    this->wreck_roll_byte = std::rand() & 0xFF;
}

void SCJetpPlane::updatePlaneStatus() {
    float V = sqrtf(this->vx * this->vx + this->vy * this->vy + this->vz * this->vz);
    this->airspeed = (int)(V * 1.944f); // m/s -> noeuds, pour les instruments existants
    this->climbspeed = (short)this->vy; // m/s
    // G meter (sub_48639, jdyn +7Ch): body-vertical component of thrust + lift + drag, over mass and g, gravity
    // excluded. At high alpha the drag's share of that axis counts too (lift alone read low).
    float normal_force = this->lift_vector.y + this->side_vector.y + this->drag_vector.y + this->thrust_vector.y;
    this->g_load = (normal_force * this->inverse_mass) / G_SI;
    this->ax = this->acceleration.x;
    this->ay = this->acceleration.y;
    this->az = this->acceleration.z;
}

void SCJetpPlane::Simulate() {
    // blown up in the air (kill handler raw 0xa5ff0): nothing left to fly or draw
    if (this->blown_up) {
        return;
    }
    if (!this->entity_loaded)
        this->loadFromEntity();
    this->updateDamageGains();
    this->updateMass();

    float dt = GameTimer::getInstance().getDeltaTime();
    if (dt <= 0.0f)
        dt = 1.0f / 30.0f;
    this->tps = 1.0f / dt;
    this->fps_knots = this->tps * (3600.0f / 6082.0f);

    if (this->chaff_timer > 0)
        this->chaff_timer -= dt;
    if (this->flare_timer > 0)
        this->flare_timer -= dt;
    this->updateWeaponTimers(dt);

    this->groundlevel = this->area->getY(this->x, this->z);

    if (this->kinematic_mode) {
        this->computeThrust();
        this->simulateKinematic(dt);
    } else {
        this->computeGravity();
        this->processInput();
        this->updatePosition();
        this->updateSpeedOfSound();
        this->checkStatus();
        this->computeLift();
        this->computeThrust();
        this->computeDrag();
        this->updateForces();
        this->updateAcceleration();
        this->updateVelocity();
    }
    this->updatePlaneStatus();
    // Consommation carburant : facteur MIL/PC x SFC x cran x dt (PhysicsTicks, DATA_MODEL.md §6.2).
    if (this->fuel_kg <= 0.0f) {
        this->fuel_kg = 0.0f;
        this->thrust_force = 0.0f;
    } else if (this->thrust > 0) {
        this->fuel_kg -= this->fuelBurnPerSecond() * dt;
        if (this->fuel_kg < 0.0f)
            this->fuel_kg = 0.0f;
    }
    this->fuel = (int)this->fuel_kg;

    if (this->wheels) {
        this->wheel_anim--;
        if (this->wheel_anim == 0) {
            this->wheel_index++;
            if (this->wheel_index > 5)
                this->wheel_index = 5;
            this->wheel_anim = 10;
        }
    } else if (this->wheel_index >= 1) {
        this->wheel_anim--;
        if (this->wheel_anim == 0) {
            this->wheel_index--;
            if (this->wheel_index < 1)
                this->wheel_index = 0;
            this->wheel_anim = 10;
        }
    } else {
        this->wheel_index = 0;
    }

    for (auto sim_obj : this->weaps_object) {
        sim_obj->Simulate(this->tps);
    }
    // Purge des objets d'armement detruits (boucle explicite, pas de lambda).
    size_t writeIndex = 0;
    for (size_t readIndex = 0; readIndex < this->weaps_object.size(); ++readIndex) {
        if (this->weaps_object[readIndex]->alive) {
            this->weaps_object[writeIndex] = this->weaps_object[readIndex];
            ++writeIndex;
        } else {
            this->pilot->mission->onWeaponRemoved(this->weaps_object[readIndex]);
        }
    }
    this->weaps_object.resize(writeIndex);

    this->object->entity->position.x = this->x;
    this->object->entity->position.y = this->y;
    this->object->entity->position.z = this->z;

    this->updateSmoke();
    this->tick_counter++;
    this->azimuthf = this->yaw;
    this->elevationf = this->pitch;
    this->twist = this->roll;
}

float SCJetpPlane::componentGain(const char *first, const char *second) {
    float current = 0.0f;
    float initial = 0.0f;
    for (auto &system : this->object->entity->sysm) {
        for (auto &sub_system : system.second) {
            if (sub_system.first == first || (second != nullptr && sub_system.first == second)) {
                initial += (float) sub_system.second;
                auto health_system = this->system_health.find(system.first);
                if (health_system == this->system_health.end() || health_system->second.find(sub_system.first) == health_system->second.end()) {
                    current += (float) sub_system.second;
                } else {
                    current += (float) health_system->second[sub_system.first];
                }
            }
        }
    }
    if (initial <= 0.0f) {
        return 1.0f;
    }
    return current / initial;
}

void SCJetpPlane::hitShake(float dt) {
    if (this->hit_shake_timer88 <= 0) {
        this->shake_frame_valid = false;
        return;
    }
    // sub_4F9E6, mode 0: the timer counts down by the frame step, and runs while it stays above 0
    this->hit_shake_timer88 -= (int32_t) lroundf(dt * 256.0f);
    if (this->hit_shake_timer88 <= 0) {
        this->shake_frame_valid = false;
        return;
    }
    // ptw rows are the body axes in the engine's world (x east, y up, z south): right, up, back. The original's rows
    // are right, nose, up in (east, north, up), the nose as long as frame_nose_scale says.
    Matrix &m = this->ptw;
    bool moved = !this->shake_frame_valid;
    for (int i = 0; i < 3 && !moved; i++) {
        for (int j = 0; j < 3; j++) {
            if (m.v[i][j] != this->shake_written[i][j]) {
                moved = true;
                break;
            }
        }
    }
    int32_t(&f)[3][3] = this->shake_frame88;
    auto toOrig = [](const float *row, float scale, int32_t out[3]) {
        out[0] = (int32_t) lroundf(row[0] * scale * 256.0f);
        out[1] = (int32_t) lroundf(-row[2] * scale * 256.0f);
        out[2] = (int32_t) lroundf(row[1] * scale * 256.0f);
    };
    if (moved) {
        toOrig(m.v[0], 1.0f, f[0]);
        toOrig(m.v[2], -this->frame_nose_scale, f[1]);
        toOrig(m.v[1], 1.0f, f[2]);
    }
    SCMissFixed::Matrix fm;
    std::copy(&f[0][0], &f[0][0] + 9, &fm.r[0][0]);
    int32_t angle = this->hit_shake_sign * this->hit_shake_timer88;
    fm.pitchOrtho(angle);
    fm.yawOrtho(angle);
    this->hit_shake_sign = -this->hit_shake_sign;
    std::copy(&fm.r[0][0], &fm.r[0][0] + 9, &f[0][0]);
    // back into ptw: unit rows, the nose's length kept in frame_nose_scale (the orthonormalise gives a full one)
    auto unit = [](const int32_t v[3], float out[3]) {
        float n = sqrtf((float) v[0] * v[0] + (float) v[1] * v[1] + (float) v[2] * v[2]);
        if (n <= 0.0f) {
            return 0.0f;
        }
        out[0] = (float) v[0] / n;
        out[1] = (float) v[1] / n;
        out[2] = (float) v[2] / n;
        return n / 256.0f;
    };
    float right[3], nose[3], up[3];
    unit(f[0], right);
    float noseLength = unit(f[1], nose);
    unit(f[2], up);
    if (noseLength > 0.0f) {
        this->frame_nose_scale = noseLength;
    }
    float rows[3][3] = {{right[0], right[2], -right[1]}, {up[0], up[2], -up[1]}, {-nose[0], -nose[2], nose[1]}};
    for (int i = 0; i < 3; i++) {
        for (int j = 0; j < 3; j++) {
            m.v[i][j] = rows[i][j];
            this->shake_written[i][j] = rows[i][j];
        }
    }
    this->shake_frame_valid = true;
}

void SCJetpPlane::updateMass() {
    float stores_kg = 0.0f;
    for (auto hardpoint : this->weaps_load) {
        if (hardpoint == nullptr || hardpoint->objct == nullptr) {
            continue;
        }
        stores_kg += hardpoint->nb_weap * (float)hardpoint->objct->weight_in_kg;
    }
    this->mass_kg = this->empty_mass_kg + this->fuel_kg + stores_kg;
    this->W = this->mass_kg;
    this->inverse_mass = (this->mass_kg > 0.0f) ? (1.0f / this->mass_kg) : 0.0f;
}

void SCJetpPlane::updateDamageGains() {
    this->g_engine = this->componentGain("ENGINE", nullptr);
    this->g_fuel = this->componentGain("FUEL", nullptr);
    this->g_wing = this->componentGain("LWING", "RWING");
    this->g_elevator = this->componentGain("ELEVATOR", nullptr);
    this->g_rudder = this->componentGain("RUDDER", nullptr);
    this->g_aileron = this->componentGain("AILERON", nullptr);
}

float SCJetpPlane::maxRollRate() {
    float rate = this->max_turn_rate_dps;
    float flow = sqrtf(this->alpha_deg * this->alpha_deg + this->beta_deg * this->beta_deg);
    float onset = this->stall_alpha_deg - 5.0f;
    if (flow > onset) {
        rate /= (flow - onset + 1.0f);
    }
    float V = sqrtf(this->vx * this->vx + this->vy * this->vy + this->vz * this->vz);
    if (V < this->control_speed_ms) {
        rate *= V / this->control_speed_ms;
    }
    return rate;
}

// Fuel burn per second: MIL/PC factor x SFC x throttle notch, times 10 - 9 x FUEL health (a holed tank leaks)
float SCJetpPlane::fuelBurnPerSecond() {
    if (this->thrust <= 0) {
        return 0.0f;
    }
    float notch = this->thrust / 10.0f;
    float factor = (notch <= 5.0f) ? notch * (51.0f / 256.0f) : notch * (76.0f / 256.0f);
    float burn = (10.0f - 9.0f * this->g_fuel) * this->sfc;
    if (factor > 0.0f) {
        burn *= factor;
    }
    return burn;
}

// Autopilot jump (IDA sub_49242): the fuel of the flight time, distance / speed, at the current burn rate
void SCJetpPlane::burnFuelFor(float seconds) {
    if (seconds <= 0.0f) {
        return;
    }
    this->updateDamageGains();
    float used = this->fuelBurnPerSecond() * seconds;
    this->fuel_kg = (std::max)(0.0f, this->fuel_kg - used);
    this->fuel = (int) this->fuel_kg;
    printf("autopilot: %.0f s of flight, %.0f fuel used, %.0f left\n", seconds, used, this->fuel_kg);
}
