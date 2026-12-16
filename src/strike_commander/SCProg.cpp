#include "precomp.h"
#include "../engine/gametimer.h"
#include "SCAIBrain.h"

// Table des instructions des scripts de mission de Strike Commander : numéro → fonction membre.
std::map<uint8_t, SCProg::Instruction> SCProg::buildInstructionTable() {
    std::map<uint8_t, Instruction> table;
    table[OP_EXIT_PROG] = &SCProg::opExitProg;
    // opcode 0 is END too in the original (both go to 4c6a:02e7); the scripts use it, e.g. "GOTO_W END LBL(97) ..."
    table[OP_NOOP] = &SCProg::opExitProg;
    table[OP_SPOT_DATA] = &SCProg::opSpotData;
    table[OP_SET_LABEL] = &SCProg::opSetLabel;
    table[OP_MOVE_VALUE_TO_WORK_REGISTER] = &SCProg::opMoveValueToWorkRegister;
    table[OP_GOTO_IF_CURRENT_COMMAND_IN_PROGRESS] = &SCProg::opGotoIfCurrentCommandInProgress;
    table[OP_IF_TARGET_IN_AREA] = &SCProg::opIfTargetInArea;
    table[OP_ADD_1_TO_FLAG] = &SCProg::opAdd1ToFlag;
    table[OP_REMOVE_1_TO_FLAG] = &SCProg::opRemove1ToFlag;
    table[OP_ADD_WORK_REGISTER_TO_FLAG] = &SCProg::opAddWorkRegisterToFlag;
    table[OP_INSTANT_DESTROY_TARGET] = &SCProg::opInstantDestroyTarget;
    table[OP_SET_WAIT_FOR_SECONDS] = &SCProg::opSetWaitForSeconds;
    table[OP_SET_OBJ_TAKE_OFF] = &SCProg::opSetObjTakeOff;
    table[OP_SET_OBJ_LAND] = &SCProg::opSetObjLand;
    table[OP_SET_OBJ_FLY_TO_WP] = &SCProg::opSetObjFlyToWp;
    table[OP_SET_OBJ_FLY_TO_AREA] = &SCProg::opSetObjFlyToArea;
    table[OP_SET_OBJ_DESTROY_TARGET] = &SCProg::opSetObjDestroyTarget;
    table[OP_SET_OBJ_DEFEND_TARGET] = &SCProg::opSetObjDefendTarget;
    table[OP_SET_OBJ_DEFEND_AREA] = &SCProg::opSetObjDefendArea;
    table[OP_SET_MESSAGE] = &SCProg::opSetMessage;
    table[OP_SET_OBJ_FOLLOW_ALLY] = &SCProg::opSetObjFollowAlly;
    table[OP_DEACTIVATE_OBJ] = &SCProg::opDeactivateObj;
    table[OP_SHOW_ON_NAV_MAP] = &SCProg::opShowHideOnNavMap;
    table[OP_HIDE_FROM_NAV_MAP] = &SCProg::opShowHideOnNavMap;
    table[OP_JOIN_PLAYER_TEAM] = &SCProg::opJoinLeavePlayerTeam;
    table[OP_LEAVE_PLAYER_TEAM] = &SCProg::opJoinLeavePlayerTeam;
    table[OP_PACIFY_TARGET] = &SCProg::opPacifyTarget;
    table[OP_SET_OBJ_PATROL_POSITION] = &SCProg::opSetObjPatrolPosition;
    table[OP_ACTIVATE_OBJ] = &SCProg::opActivateObj;
    table[OP_MOVE_FLAG_TO_WORK_REGISTER] = &SCProg::opMoveFlagToWorkRegister;
    table[OP_SAVE_VALUE_TO_GAMFLOW_REGISTER] = &SCProg::opSaveValueToGameflowRegister;
    table[OP_SET_EXIT_CODE] = &SCProg::opSetExitCode;
    table[OP_MOVE_WORK_REGISTER_TO_FLAG] = &SCProg::opMoveWorkRegisterToFlag;
    table[OP_EXECUTE_CALL] = &SCProg::opExecuteCall;
    table[OP_EXEC_SUB_PROG] = &SCProg::opExecSubProg;
    table[OP_CMP_WORK_WITH_VALUE] = &SCProg::opCmpWorkWithValue;
    table[OP_CMP_VALUE_WITH_WORK] = &SCProg::opCmpValueWithWork;
    table[OP_BRANCH_IF_EQUAL] = &SCProg::opBranchIfEqual;
    table[OP_BRANCH_IF_NOT_EQUAL] = &SCProg::opBranchIfNotEqual;
    table[OP_BRANCH_IF_LESS] = &SCProg::opBranchIfLess;
    table[OP_BRANCH_IF_GREATER] = &SCProg::opBranchIfGreater;
    table[OP_SELECT_FLAG_208] = &SCProg::opSelectFlag208;
    table[OP_DIST_TO_TARGET] = &SCProg::opDistToTarget;
    table[OP_DIST_TO_SPOT] = &SCProg::opDistToSpot;
    table[OP_IS_TARGET_ALIVE] = &SCProg::opIsTargetAlive;
    table[OP_IS_TARGET_ACTIVE] = &SCProg::opIsTargetActive;
    table[OP_SET_FLAG_TO_TRUE] = &SCProg::opSetFlagToTrue;
    table[OP_SET_FLAG_TO_FALSE] = &SCProg::opSetFlagToFalse;
    table[OP_TEST_FLAG] = &SCProg::opTestFlag;
    table[OP_MUL_VALUE_WITH_WORK] = &SCProg::opMulValueWithWork;
    table[OP_ENABLE_SCENE] = &SCProg::opEnableScene;
    table[OP_DISABLE_SCENE] = &SCProg::opDisableScene;
    table[OP_MOVE_RANDOM_TO_WORK_REGISTER] = &SCProg::opMoveRandomToWorkRegister;
    table[OP_ADD_VALUE_TO_WORK] = &SCProg::opAddValueToWork;
    table[OP_ADD_FLAG_TO_WORK] = &SCProg::opAddFlagToWork;
    table[OP_SUB_VALUE_FROM_WORK] = &SCProg::opSubValueFromWork;
    table[OP_SUB_FLAG_FROM_WORK] = &SCProg::opSubFlagFromWork;
    table[OP_AND_FLAG_WITH_WORK] = &SCProg::opAndFlagWithWork;
    table[OP_MUL_FLAG_WITH_WORK] = &SCProg::opMulFlagWithWork;
    table[OP_BRANCH_IF_LESS_EQUAL] = &SCProg::opBranchIfLessEqual;
    table[OP_GOTO] = &SCProg::opGoto;
    table[OP_IF_SCENE_ENABLED] = &SCProg::opIfSceneEnabled;
    table[OP_SET_OBJ_ATTACK_AREA] = &SCProg::opSetObjAttackArea;
    table[OP_SET_PATROL_ALTITUDE] = &SCProg::opSetPatrolAltitude;
    table[OP_SET_PATROL_SPEED] = &SCProg::opSetPatrolSpeed;
    table[OP_SET_ESCORT_OF] = &SCProg::opSetEscortOf;
    return table;
}

// Construite au premier appel, puis partagée par tous les SCProg.
const std::map<uint8_t, SCProg::Instruction> &SCProg::instructionTable() {
    static const std::map<uint8_t, Instruction> table = SCProg::buildInstructionTable();
    return table;
}

// Parcourt le script : chaque instruction est passée à sa fonction (instructionTable), qui tient compte de l'état
// du processeur (exec faux pendant un saut vers jump_to). Une instruction jouée, ou le label qui termine un saut, est
// notée dans les traces. OP_EXIT_PROG arrête le parcours (stopped).
void SCProg::execute() {
    this->pc = 0;
    this->jump_to = 0;
    this->exec = true;
    this->stopped = false;
    this->work_register = 0;
    this->compare_flag = prog_compare_return_values::PROG_CMP_UNSET;
    this->spot = nullptr;
    this->actor->executed_opcodes.clear();
    this->actor->executed_opcodes.shrink_to_fit();
    this->mission->progs_traces[this->prog_id].clear();
    this->mission->progs_traces[this->prog_id].shrink_to_fit();
    const std::map<uint8_t, Instruction> &table = this->instructionTable();
    for (this->pc = 0; this->pc < this->prog.size(); this->pc++) {
        const PROG &instruction = this->prog[this->pc];
        bool was_executing = this->exec;
        auto found = table.find(instruction.opcode);
        if (found != table.end()) {
            (this->*(found->second))(instruction);
        }
        if (was_executing || this->exec) {
            this->actor->executed_opcodes.push_back((uint8_t)this->pc);
            this->mission->progs_traces[this->prog_id].push_back((uint8_t)this->pc);
        }
        if (this->stopped) {
            return;
        }
    }
}

// The original label search (4c6a:0x17f) looks forward from the jump and stops at an opcode 0; when the label is not
// found the program counter is left alone and the script goes on with the next instruction.
void SCProg::jumpTo(size_t label) {
    for (size_t i = this->pc + 1; i < this->prog.size(); i++) {
        if (this->prog[i].opcode == OP_NOOP) {
            break;
        }
        if (this->prog[i].opcode == OP_SET_LABEL && this->prog[i].arg == label) {
            this->jump_to = label;
            this->exec = false;
            return;
        }
    }
}

int16_t SCProg::flagValue(uint16_t index) const {
    const std::vector<int16_t> &flags = this->mission->mission->mission_data.flags;
    return index < flags.size() ? flags[index] : 0;
}

void SCProg::setFlag(uint16_t index, int value) {
    std::vector<int16_t> &flags = this->mission->mission->mission_data.flags;
    if (index < flags.size()) {
        flags[index] = (int16_t)value;
    }
}

SCMissionActors *SCProg::findActor(uint16_t actor_id) {
    for (auto candidate : this->mission->actors) {
        if (candidate->actor_id == actor_id) {
            return candidate;
        }
    }
    return nullptr;
}

SCMissionActors *SCProg::targetActor(uint16_t arg) {
    if (arg == 255) {
        return this->actor;
    }
    return this->findActor(arg);
}

void SCProg::opExitProg(const PROG &instruction) {
    if (!this->exec) {
        return;
    }
    this->stopped = true;
}

void SCProg::opSpotData(const PROG &instruction) {
    if (!this->exec) {
        return;
    }
    if (instruction.arg < this->mission->mission->mission_data.spots.size()) {
        this->spot = this->mission->mission->mission_data.spots[instruction.arg];
    }
}

// Seule instruction qui agit pendant un saut : le label cherché rétablit l'exécution.
void SCProg::opSetLabel(const PROG &instruction) {
    if (this->jump_to == instruction.arg) {
        this->exec = true;
    }
}

void SCProg::opMoveValueToWorkRegister(const PROG &instruction) {
    if (!this->exec) {
        return;
    }
    this->setWork(instruction.arg);
}

void SCProg::opGotoIfCurrentCommandInProgress(const PROG &instruction) {
    if (!this->exec) {
        return;
    }
    if (this->task_state != 0) {
        this->jumpTo(instruction.arg);
    }
}

void SCProg::opIfTargetInArea(const PROG &instruction) {
    if (!this->exec) {
        return;
    }
    if (this->actor->ifTargetInSameArea(instruction.arg)) {
        this->compare_flag = prog_compare_return_values::PROG_CMP_EQUAL;
    } else {
        this->compare_flag = prog_compare_return_values::PROG_CMP_NOT_EQUAL;
    }
}

void SCProg::opAdd1ToFlag(const PROG &instruction) {
    if (!this->exec) {
        return;
    }
    this->setFlag(instruction.arg, this->flagValue(instruction.arg) + 1);
}

void SCProg::opRemove1ToFlag(const PROG &instruction) {
    if (!this->exec) {
        return;
    }
    this->setFlag(instruction.arg, this->flagValue(instruction.arg) - 1);
}

void SCProg::opAddWorkRegisterToFlag(const PROG &instruction) {
    if (!this->exec) {
        return;
    }
    this->setFlag(instruction.arg, this->flagValue(instruction.arg) + this->work_register);
}

void SCProg::opInstantDestroyTarget(const PROG &instruction) {
    if (!this->exec) {
        return;
    }
    // INSTANT_DESTROY(255): the actor destroys itself, e.g. the Giza charges of MISN-5BB that go off when activated.
    SCMissionActors *actor = this->targetActor(instruction.arg);
    if (actor == nullptr) {
        return;
    }
    // case 94h -> sub_524EB (GOG 5E271, exact): the world object is killed through its controller (sub_6BFBF ->
    // sub_9B78D, vtable +0Ch), then sub_524B4 clears the active bit, sets the destroyed bit and runs the object's
    // on-destroyed program (+4Ah) at once. The kill leaves an aircraft a falling wreck: MISN-2A's Learjet, killed by
    // its own program 3 s after it appears, climbs on and dives into the ground about 30 s later in the original
    // (checked live), and its on-destroyed program 6 sets flags 5 and 1 (flag 1 is the mission's success).
    // So only the object dies here: onMissionUpdate's destroyed event runs the program (and, for a ground object,
    // clears is_active and swaps in the destroyed shape); an aircraft keeps flying as a wreck until it hits the
    // ground. Before, is_destroyed / is_active were set here, which skipped the event: the program never ran and a
    // killed aircraft froze in the air.
    actor->kill_credited = true;  // a scripted kill: no killer to credit
    actor->object->alive = false;
    // the killed pilot's call, gated as the kill handler's (1911:129a forced 0): the original's Learjet queues 0Ah
    // ("Breaking up... I'm finished.") in the frame of its kill (radio_queue_watch.py). The kill handler's eject roll
    // (9 instead) was not checked for a scripted kill.
    if (actor->plane != nullptr && actor->brain != nullptr) {
        actor->brain->say(0x0A);
    }
    if (actor->plane == nullptr && actor->object->entity != nullptr && actor->object->entity->explos != nullptr &&
        actor->object->entity->explos->objct != nullptr) {
        actor->mission->explosions.push_back(new SCExplosion(actor->object->entity->explos->objct, actor->object->position));
    }
}

// Expr_VM_Interpreter_51106 cas 0xA0 : minuteur de l'objet de mission (+0x3A), global pour une scene
void SCProg::opSetWaitForSeconds(const PROG &instruction) {
    if (!this->exec) {
        return;
    }
    float &timer = this->scene_script ? this->mission->scene_wait_timer : this->actor->wait_timer;
    this->task_state = 1;
    if (timer == 0.0f) {
        timer = (float)instruction.arg;
    } else {
        timer -= GameTimer::getInstance().getDeltaTime();
        if (timer <= 0.0f) {
            timer = 0.0f;
            this->task_state = 0;
        }
    }
}

void SCProg::opSetObjTakeOff(const PROG &instruction) {
    if (!this->exec) {
        return;
    }
    this->task_state = this->actor->setObjective(OP_SET_OBJ_TAKE_OFF, instruction.arg) ? 1 : 0;
}

void SCProg::opSetObjLand(const PROG &instruction) {
    if (!this->exec) {
        return;
    }
    this->task_state = this->actor->setObjective(OP_SET_OBJ_LAND, instruction.arg) ? 1 : 0;
    // Expr_VM_ReadNextToken_50F85 : un opcode 9 qui suit fournit le 2e operande (spot de toucher)
    bool has_second = this->pc + 1 < this->prog.size() && this->prog[this->pc + 1].opcode == OP_SPOT_DATA;
    uint8_t touchdown = has_second ? (uint8_t)this->prog[this->pc + 1].arg : 0xFF;
    if (this->actor->current_command == OP_SET_OBJ_LAND && this->actor->current_command_arg == instruction.arg) {
        this->actor->current_command_arg2 = touchdown;
    }
    // the player's nav plan: the landing nav point keeps its touchdown spot for the automatic landing
    if (this->actor == this->mission->player && !this->mission->waypoints.empty() &&
        this->mission->waypoints.back()->spot_id == instruction.arg) {
        this->mission->waypoints.back()->touchdown_spot = touchdown;
    }
}

void SCProg::opSetObjFlyToWp(const PROG &instruction) {
    if (!this->exec) {
        return;
    }
    this->task_state = this->actor->setObjective(OP_SET_OBJ_FLY_TO_WP, instruction.arg) ? 1 : 0;
    if (this->actor->current_command == OP_SET_OBJ_FLY_TO_WP && this->actor->current_command_arg == instruction.arg) {
        // 2e operande (opcode 9) : vitesse voulue a l'arrivee (Goal_SetObjective_A307 -> +0x12B)
        bool has_second = this->pc + 1 < this->prog.size() && this->prog[this->pc + 1].opcode == OP_SPOT_DATA;
        this->actor->current_command_arg2 = has_second ? (uint8_t)this->prog[this->pc + 1].arg : 0xFF;
    }
}

// Expr_VM_Interpreter_51106 : 0xA6 -> cas par defaut, pas d'appel natif ; seul le joueur l'exploite
void SCProg::opSetObjFlyToArea(const PROG &instruction) {
    if (!this->exec) {
        return;
    }
    this->actor->setObjective(OP_SET_OBJ_FLY_TO_AREA, instruction.arg);
}

void SCProg::opSetObjDestroyTarget(const PROG &instruction) {
    if (!this->exec) {
        return;
    }
    this->task_state = this->actor->setObjective(OP_SET_OBJ_DESTROY_TARGET, instruction.arg) ? 1 : 0;
}

void SCProg::opSetObjDefendTarget(const PROG &instruction) {
    if (!this->exec) {
        return;
    }
    // 0x56823: an id that is not found (e.g. 255, used by C2 and CY) returns 1 and leaves the goal unchanged
    if (this->findActor(instruction.arg) == nullptr) {
        this->task_state = 1;
        return;
    }
    this->task_state = this->actor->setObjective(OP_SET_OBJ_DEFEND_TARGET, instruction.arg) ? 1 : 0;
}

void SCProg::opSetObjDefendArea(const PROG &instruction) {
    if (!this->exec) {
        return;
    }
    this->task_state = this->actor->setObjective(OP_SET_OBJ_DEFEND_AREA, instruction.arg) ? 1 : 0;
}

// AC (STRIKE.EXE 0x565d2 / 0x100bb): attack whatever threat comes near spot[arg] (the combat selector that DESTROY_T
// uses, around that centre); the goal is never complete, so task_state stays 1 while the object is alive. The
// engine's nearest behaviour is DEFEND_AREA around the same spot. Used by 6X P4/P5 ("AC(3) OP9(19) GOTO_IF_BUSY").
void SCProg::opSetObjAttackArea(const PROG &instruction) {
    if (!this->exec) {
        return;
    }
    // its own order in the AI (SCAIBrain::attackAreaOrder), not DEFEND_AREA
    this->actor->setObjective(OP_SET_OBJ_ATTACK_AREA, instruction.arg);
    if (this->actor->current_command == OP_SET_OBJ_ATTACK_AREA && this->actor->current_command_arg == instruction.arg) {
        // second operand (opcode 9, decoder raw 0x549c9): the spot holding the patrol radius / speed / altitude
        bool has_second = this->pc + 1 < this->prog.size() && this->prog[this->pc + 1].opcode == OP_SPOT_DATA;
        this->actor->current_command_arg2 = has_second ? (uint8_t)this->prog[this->pc + 1].arg : 0xFF;
    }
    this->task_state = this->actor->is_destroyed ? 0 : 1;
}

int32_t SCProg::missionNumber(uint16_t index) const {
    const std::vector<uint8_t> &nums = this->mission->mission->mission_data.nums;
    size_t at = (size_t)index * 4;
    if (at + 4 > nums.size()) {
        return 0;
    }
    return (int32_t)((uint32_t)nums[at] | ((uint32_t)nums[at + 1] << 8) | ((uint32_t)nums[at + 2] << 16) |
                     ((uint32_t)nums[at + 3] << 24));
}

// B1 (0x56868): patrol altitude above the ground = NUMS[n]; the goal is unchanged (7A: PATROL(8) B2(0) B1(1))
void SCProg::opSetPatrolAltitude(const PROG &instruction) {
    if (!this->exec) {
        return;
    }
    if (this->actor->brain != nullptr) {
        this->actor->brain->setPatrolAltitude((float)this->missionNumber(instruction.arg));
    }
}

// B2 (0x56974): patrol speed = NUMS[n] (7A, 10X)
void SCProg::opSetPatrolSpeed(const PROG &instruction) {
    if (!this->exec) {
        return;
    }
    if (this->actor->brain != nullptr) {
        this->actor->brain->setPatrolSpeed((float)this->missionNumber(instruction.arg));
    }
}

// B5 (0x568f3): raw id lookup (255 is not "self" here, so B5(255) does nothing); returns 0 when not found
void SCProg::opSetEscortOf(const PROG &instruction) {
    if (!this->exec) {
        return;
    }
    SCMissionActors *escorted = this->findActor(instruction.arg);
    if (escorted == nullptr) {
        this->task_state = 0;
        return;
    }
    this->actor->escort_of = escorted;
}

void SCProg::opSetMessage(const PROG &instruction) {
    if (!this->exec) {
        return;
    }
    printf("PROG %d: %s#%d PLAY MESSAGE %d\n", (int) this->prog_id, this->actor->actor_name.c_str(),
           this->actor->actor_id, (int) instruction.arg);
    this->actor->setMessage(instruction.arg);
}

// MissionScript_CallNativeHandler_52513 cas 0xAA : 0xFF = allie par defaut (PART octet 46),
// poste = mots PART 48/50/52 (cote, avant, haut)
void SCProg::opSetObjFollowAlly(const PROG &instruction) {
    if (!this->exec) {
        return;
    }
    uint8_t leader_arg = (uint8_t)instruction.arg;
    MISN_PART *part = this->actor->object;
    if (leader_arg == 0xFF && part != nullptr) {
        leader_arg = part->follow_ally;
    }
    this->task_state = this->actor->setObjective(OP_SET_OBJ_FOLLOW_ALLY, leader_arg) ? 1 : 0;
    if (part != nullptr && this->actor->current_command == OP_SET_OBJ_FOLLOW_ALLY && this->actor->current_command_arg == leader_arg) {
        this->actor->follow_slot = Vector3D((float)part->formation_side, (float)part->formation_ahead, (float)part->formation_up);
        this->actor->follow_slot_set = true;
    }
}

// Expr_VM_Interpreter_51106 cas 0x91 : Expr_Node_ClearDirtyAndNotify_5242A (inverse de 0x90)
void SCProg::opDeactivateObj(const PROG &instruction) {
    if (!this->exec) {
        return;
    }
    // DEACTIVATE_OBJ(255): the actor deactivates itself (3 uses in the mission data).
    if (instruction.arg == 255) {
        if (this->actor != nullptr) {
            this->actor->is_active = false;
        }
        return;
    }
    this->actor->deactivate(instruction.arg);
}

// Expr_VM_Interpreter_51106 cas 0xB6 / 0xB7 : bit 4 de +0x39, lu par NavMap_DrawMissionObjects_7EDCA ; 255 = soi
void SCProg::opShowHideOnNavMap(const PROG &instruction) {
    if (!this->exec) {
        return;
    }
    SCMissionActors *shown = nullptr;
    if (instruction.arg == 255) {
        shown = this->actor;
    } else {
        shown = this->findActor(instruction.arg);
    }
    if (shown != nullptr) {
        shown->on_nav_map = instruction.opcode == OP_SHOW_ON_NAV_MAP;
    }
}

// Expr_VM_Interpreter_51106 cas 0xB8 / 0xB9 : bit 5 de +0x39 (suit le joueur au pilote automatique,
// lu par MissionScenario_QueryFieldWrapper_A7FF0 depuis UIScript_ParseAndEvaluate_7A054) ; 255 = soi
void SCProg::opJoinLeavePlayerTeam(const PROG &instruction) {
    if (!this->exec) {
        return;
    }
    SCMissionActors *member = nullptr;
    if (instruction.arg == 255) {
        member = this->actor;
    } else {
        member = this->findActor(instruction.arg);
    }
    if (member != nullptr) {
        std::vector<SCMissionActors *> &team = this->mission->friendlies;
        auto it = std::find(team.begin(), team.end(), member);
        if (instruction.opcode == OP_JOIN_PLAYER_TEAM && it == team.end()) {
            team.push_back(member);
        } else if (instruction.opcode == OP_LEAVE_PLAYER_TEAM && it != team.end()) {
            team.erase(it);
        }
    }
}

void SCProg::opPacifyTarget(const PROG &instruction) {
    if (!this->exec) {
        return;
    }
    // PACIFY_TARGET(255): the actor pacifies itself (10 uses in the mission data).
    SCMissionActors *actr = this->targetActor(instruction.arg);
    // The original (4c6a:0d87) always writes task_state: 0 for a missing or destroyed target, 1 for a ground weapon.
    if (actr == nullptr || actr->is_active != true || actr->is_destroyed != false) {
        this->task_state = 0;
        return;
    }
    if (actr->plane != nullptr) {
        bool task_result = actr->setObjective(OP_SET_OBJ_PATROL_POSITION, instruction.arg);
        this->task_state = task_result ? 1 : 0;
    } else if (actr->object->entity->entity_type == EntityType::swpn && actr->object->entity->swpn_data != nullptr) {
        actr->object->entity->swpn_data->weapons_round = 0;
        this->task_state = 1;
    } else {
        this->task_state = 0;
    }
}

void SCProg::opSetObjPatrolPosition(const PROG &instruction) {
    if (!this->exec) {
        return;
    }
    this->actor->setObjective(OP_SET_OBJ_PATROL_POSITION, instruction.arg);
}

void SCProg::opActivateObj(const PROG &instruction) {
    if (!this->exec) {
        return;
    }
    this->actor->activateTarget(instruction.arg);
}

void SCProg::opMoveFlagToWorkRegister(const PROG &instruction) {
    if (!this->exec) {
        return;
    }
    this->setWork(this->flagValue(instruction.arg));
}

// Expr_VM_Interpreter_51106 cas 0x14 : STAT[n], 8 valeurs (n < 8)
void SCProg::opSaveValueToGameflowRegister(const PROG &instruction) {
    if (!this->exec) {
        return;
    }
    if (instruction.arg < 8) {
        auto stat = this->mission->gameflow_registers.find(instruction.arg);
        if (stat == this->mission->gameflow_registers.end() || stat->second != (int16_t)this->work_register) {
            printf("PROG %d: STAT[%d] = %d\n", this->prog_id, instruction.arg, this->work_register);
        }
        this->mission->gameflow_registers[instruction.arg] = (int16_t)this->work_register;
    }
}

// Expr_VM_Interpreter_51106 cas 0x0F : byte_706AF = n
void SCProg::opSetExitCode(const PROG &instruction) {
    if (!this->exec) {
        return;
    }
    this->mission->setExitCode((uint8_t)instruction.arg, "script de mission");
}

void SCProg::opMoveWorkRegisterToFlag(const PROG &instruction) {
    if (!this->exec) {
        return;
    }
    // 0x50 F=W stores the whole 16-bit word (4c6a:07ca)
    this->setFlag(instruction.arg, this->work_register);
}

void SCProg::opExecuteCall(const PROG &instruction) {
    if (!this->exec) {
        return;
    }
    this->jumpTo(this->work_register);
}

void SCProg::opExecSubProg(const PROG &instruction) {
    if (!this->exec) {
        return;
    }
    if (instruction.arg < this->mission->mission->mission_data.prog.size()) {
        std::vector<PROG> *sub_prog = this->mission->mission->mission_data.prog[instruction.arg];
        SCProg *sub_prog_obj = this->mission->createProg(this->actor, *sub_prog, instruction.arg);
        sub_prog_obj->task_state = this->task_state;
        sub_prog_obj->scene_script = this->scene_script;
        sub_prog_obj->execute();
        this->task_state = sub_prog_obj->task_state;
        delete sub_prog_obj;
    }
}

void SCProg::opCmpWorkWithValue(const PROG &instruction) {
    if (!this->exec) {
        return;
    }
    this->compare_flag = prog_compare_return_values::PROG_CMP_UNSET;
    if (this->work_register == instruction.arg) {
        this->compare_flag |= PROG_CMP_EQUAL;
    }
    if (this->work_register < instruction.arg) {
        this->compare_flag |= PROG_CMP_LESS;
    }
    if (this->work_register > instruction.arg) {
        this->compare_flag |= PROG_CMP_GREATER;
    }
}

void SCProg::opCmpValueWithWork(const PROG &instruction) {
    if (!this->exec) {
        return;
    }
    this->compare_flag = prog_compare_return_values::PROG_CMP_UNSET;
    if (instruction.arg == this->work_register) {
        this->compare_flag |= PROG_CMP_EQUAL;
    }
    if (instruction.arg < this->work_register) {
        this->compare_flag |= PROG_CMP_LESS;
    }
    if (instruction.arg > this->work_register) {
        this->compare_flag |= PROG_CMP_GREATER;
    }
}

void SCProg::opBranchIfEqual(const PROG &instruction) {
    if (!this->exec) {
        return;
    }
    if (this->compare_flag & prog_compare_return_values::PROG_CMP_EQUAL) {
        this->jumpTo(instruction.arg);
    }
}

void SCProg::opBranchIfNotEqual(const PROG &instruction) {
    if (!this->exec) {
        return;
    }
    if (!(this->compare_flag & prog_compare_return_values::PROG_CMP_EQUAL)) {
        this->jumpTo(instruction.arg);
    }
}

void SCProg::opBranchIfLess(const PROG &instruction) {
    if (!this->exec) {
        return;
    }
    if (this->compare_flag & prog_compare_return_values::PROG_CMP_LESS) {
        this->jumpTo(instruction.arg);
    }
}

void SCProg::opBranchIfGreater(const PROG &instruction) {
    if (!this->exec) {
        return;
    }
    if (this->compare_flag & prog_compare_return_values::PROG_CMP_GREATER) {
        this->jumpTo(instruction.arg);
    }
}

// STRIKE.EXE case 0xD0: writes byte [0x4cd], which lets the autopilot engage while air-to-ground stores remain
// (sub_54503 refuses with STAY ON TARGET when it is 0).
void SCProg::opSelectFlag208(const PROG &instruction) {
    if (!this->exec) {
        return;
    }
    this->mission->autopilot_with_ordnance = instruction.arg != 0;
}

void SCProg::opDistToTarget(const PROG &instruction) {
    if (!this->exec) {
        return;
    }
    this->work_register = this->actor->getDistanceToTarget(instruction.arg);
}

void SCProg::opDistToSpot(const PROG &instruction) {
    if (!this->exec) {
        return;
    }
    this->work_register = this->actor->getDistanceToSpot(instruction.arg);
}

void SCProg::opIsTargetAlive(const PROG &instruction) {
    if (!this->exec) {
        return;
    }
    SCMissionActors *test_actor = this->findActor(instruction.arg);
    if (test_actor == nullptr) {
        return;
    }
    if (test_actor->object->alive == true) {
        this->compare_flag = prog_compare_return_values::PROG_CMP_NOT_EQUAL;
    } else {
        this->compare_flag = prog_compare_return_values::PROG_CMP_EQUAL;
    }
}

void SCProg::opIsTargetActive(const PROG &instruction) {
    if (!this->exec) {
        return;
    }
    SCMissionActors *test_actor = this->findActor(instruction.arg);
    if (test_actor == nullptr) {
        return;
    }
    if (test_actor->actor_name == "PLAYER") {
        this->compare_flag = prog_compare_return_values::PROG_CMP_EQUAL;
    } else if ((test_actor->is_active) && (test_actor->is_destroyed == false)) {
        this->compare_flag = prog_compare_return_values::PROG_CMP_EQUAL;
    } else {
        this->compare_flag = prog_compare_return_values::PROG_CMP_NOT_EQUAL;
    }
}

void SCProg::opSetFlagToTrue(const PROG &instruction) {
    if (!this->exec) {
        return;
    }
    this->setFlag(instruction.arg, 1);
}

void SCProg::opSetFlagToFalse(const PROG &instruction) {
    if (!this->exec) {
        return;
    }
    this->setFlag(instruction.arg, 0);
}

void SCProg::opTestFlag(const PROG &instruction) {
    if (!this->exec) {
        return;
    }
    // 0x45 (4c6a:0714) compares the flag with 1 (signed): EQUAL only when it is exactly 1
    const int16_t value = this->flagValue(instruction.arg);
    this->compare_flag = prog_compare_return_values::PROG_CMP_UNSET;
    if (value == 1) {
        this->compare_flag |= PROG_CMP_EQUAL;
    } else if (value < 1) {
        this->compare_flag |= PROG_CMP_LESS;
    } else {
        this->compare_flag |= PROG_CMP_GREATER;
    }
}

// 0x15 (4c6a:03b7): W = rand() * (n + 1) / 0x8000, a number 0..n
void SCProg::opMoveRandomToWorkRegister(const PROG &instruction) {
    if (!this->exec) {
        return;
    }
    const int32_t r = std::rand() & 0x7FFF;
    this->setWork((int32_t)(r * (int32_t)((int16_t)instruction.arg + 1)) / 0x8000);
}

void SCProg::opAddValueToWork(const PROG &instruction) {
    if (!this->exec) {
        return;
    }
    this->setWork(this->work_register + (int16_t)instruction.arg);
}

void SCProg::opAddFlagToWork(const PROG &instruction) {
    if (!this->exec) {
        return;
    }
    this->setWork(this->work_register + this->flagValue(instruction.arg));
}

void SCProg::opSubValueFromWork(const PROG &instruction) {
    if (!this->exec) {
        return;
    }
    this->setWork(this->work_register - (int16_t)instruction.arg);
}

void SCProg::opSubFlagFromWork(const PROG &instruction) {
    if (!this->exec) {
        return;
    }
    this->setWork(this->work_register - this->flagValue(instruction.arg));
}

void SCProg::opAndFlagWithWork(const PROG &instruction) {
    if (!this->exec) {
        return;
    }
    this->setWork(this->work_register & this->flagValue(instruction.arg));
}

void SCProg::opMulFlagWithWork(const PROG &instruction) {
    if (!this->exec) {
        return;
    }
    this->setWork(this->work_register * this->flagValue(instruction.arg));
}

// 0x4C (4c6a:07a5): branch when LESS or EQUAL
void SCProg::opBranchIfLessEqual(const PROG &instruction) {
    if (!this->exec) {
        return;
    }
    if (this->compare_flag & (PROG_CMP_LESS | PROG_CMP_EQUAL)) {
        this->jumpTo(instruction.arg);
    }
}

// 0x4E (4c6a:07bd): unconditional jump
void SCProg::opGoto(const PROG &instruction) {
    if (!this->exec) {
        return;
    }
    this->jumpTo(instruction.arg);
}

// 0x82 (4c6a:08d7): clears EQUAL, then sets it when the scene is enabled (scene numbered as by ENABLE/DISABLE_SCENE)
// Cases 0x80 / 0x81 / 0x82 of the interpreter (sub_51106) name an AREA, not a scene: sub_53034 takes entry n of the
// area list (+1Ah) and sub_532AD the first scene (0x27-byte entries, list +3Ah) whose area pointer (+4) is that
// area. Scene n and area n differ wherever a scene has no area (area -1): in TO MISN-B2, ENABLE_SCENE 2 opens the
// Jackal Base scene (scene 3, area 2), and the remake, which took scene 2 (the rendezvous, already on), never jumped
// there; in MISN-C1, ENABLE_SCENE 4 is scene 5. Seen live: the original jumps to Jackal Base after the rendezvous.
static MISN_SCEN *sceneOfArea(SCMission *mission, uint16_t area) {
    for (auto scen : mission->mission->mission_data.scenes) {
        if (scen->area_id >= 0 && (uint16_t) scen->area_id == area) {
            return scen;
        }
    }
    return nullptr;
}

void SCProg::opIfSceneEnabled(const PROG &instruction) {
    if (!this->exec) {
        return;
    }
    this->compare_flag &= ~PROG_CMP_EQUAL;
    MISN_SCEN *scen = sceneOfArea(this->mission, instruction.arg);
    if (scen != nullptr && scen->is_enabled) {
        this->compare_flag |= PROG_CMP_EQUAL;
    }
}

void SCProg::opMulValueWithWork(const PROG &instruction) {
    if (!this->exec) {
        return;
    }
    this->setWork(this->work_register * (int16_t)instruction.arg);
}

void SCProg::opEnableScene(const PROG &instruction) {
    if (!this->exec) {
        return;
    }
    if (MISN_SCEN *scen = sceneOfArea(this->mission, instruction.arg)) {
        scen->is_enabled = 1;
    }
}

void SCProg::opDisableScene(const PROG &instruction) {
    if (!this->exec) {
        return;
    }
    if (MISN_SCEN *scen = sceneOfArea(this->mission, instruction.arg)) {
        scen->is_enabled = 0;
    }
}
