#pragma once

#include "precomp.h"

class SCProg {
public:
    SCMissionActors *actor{ nullptr };
    std::vector<PROG> prog;
    SCMission *mission{ nullptr };
    uint8_t prog_id{ 0 };
    std::unordered_map<uint8_t, size_t> labels;
    int task_state{ 0 };
    bool scene_script{ false };

    SCProg(SCMissionActors *profile, std::vector<PROG> prog, SCMission *mission, uint8_t prog_id = 0) {
        this->actor = profile;
        this->prog = prog;
        this->mission = mission;
        this->prog_id = prog_id;
        this->labels.clear();
    };
    virtual ~SCProg() {
        this->prog.clear();
        this->prog.shrink_to_fit();
        this->labels.clear();
        this->actor = nullptr;
        this->mission = nullptr;
    };
    void execute();

protected:
    // Instructions du script : numéro → fonction membre, table construite une seule fois et partagée. Chaque fonction
    // lit et modifie l'état du processeur ci-dessous ; pendant un saut (exec faux), seul le label cherché agit. Une
    // autre version du jeu redéfinit instructionTable pour rendre sa propre table.
    typedef void (SCProg::*Instruction)(const PROG &);
    virtual const std::map<uint8_t, Instruction> &instructionTable();
    static std::map<uint8_t, Instruction> buildInstructionTable();

    // État du processeur, remis à zéro par execute.
    size_t pc{ 0 };
    size_t jump_to{ 0 };
    bool exec{ true };
    bool stopped{ false };
    int work_register{ 0 };
    int compare_flag{ 0 };
    SPOT *spot{ nullptr };

    void jumpTo(size_t label);
    // Mission flags are 16-bit words; an index past the end reads as 0 and is not written (as in the original).
    int16_t flagValue(uint16_t index) const;
    void setFlag(uint16_t index, int value);
    // The work register is a 16-bit signed word in the original.
    void setWork(int value) { this->work_register = (int16_t)value; }
    SCMissionActors *findActor(uint16_t actor_id);
    // Actor named by an instruction argument: 255 is the actor running the program ("soi"), as for the nav map and
    // team instructions; any other value is an actor id.
    SCMissionActors *targetActor(uint16_t arg);

    virtual void opExitProg(const PROG &instruction);
    virtual void opSpotData(const PROG &instruction);
    virtual void opSetLabel(const PROG &instruction);
    virtual void opMoveValueToWorkRegister(const PROG &instruction);
    virtual void opGotoIfCurrentCommandInProgress(const PROG &instruction);
    virtual void opIfTargetInArea(const PROG &instruction);
    virtual void opAdd1ToFlag(const PROG &instruction);
    virtual void opRemove1ToFlag(const PROG &instruction);
    virtual void opAddWorkRegisterToFlag(const PROG &instruction);
    virtual void opInstantDestroyTarget(const PROG &instruction);
    virtual void opSetWaitForSeconds(const PROG &instruction);
    virtual void opSetObjTakeOff(const PROG &instruction);
    virtual void opSetObjLand(const PROG &instruction);
    virtual void opSetObjFlyToWp(const PROG &instruction);
    virtual void opSetObjFlyToArea(const PROG &instruction);
    virtual void opSetObjDestroyTarget(const PROG &instruction);
    virtual void opSetObjDefendTarget(const PROG &instruction);
    virtual void opSetObjDefendArea(const PROG &instruction);
    virtual void opSetMessage(const PROG &instruction);
    virtual void opSetObjFollowAlly(const PROG &instruction);
    virtual void opDeactivateObj(const PROG &instruction);
    virtual void opShowHideOnNavMap(const PROG &instruction);
    virtual void opJoinLeavePlayerTeam(const PROG &instruction);
    virtual void opPacifyTarget(const PROG &instruction);
    virtual void opSetObjPatrolPosition(const PROG &instruction);
    virtual void opActivateObj(const PROG &instruction);
    virtual void opMoveFlagToWorkRegister(const PROG &instruction);
    virtual void opSaveValueToGameflowRegister(const PROG &instruction);
    virtual void opSetExitCode(const PROG &instruction);
    virtual void opMoveWorkRegisterToFlag(const PROG &instruction);
    virtual void opExecuteCall(const PROG &instruction);
    virtual void opExecSubProg(const PROG &instruction);
    virtual void opCmpWorkWithValue(const PROG &instruction);
    virtual void opCmpValueWithWork(const PROG &instruction);
    virtual void opBranchIfEqual(const PROG &instruction);
    virtual void opBranchIfNotEqual(const PROG &instruction);
    virtual void opBranchIfLess(const PROG &instruction);
    virtual void opBranchIfGreater(const PROG &instruction);
    virtual void opSelectFlag208(const PROG &instruction);
    virtual void opDistToTarget(const PROG &instruction);
    virtual void opDistToSpot(const PROG &instruction);
    virtual void opIsTargetAlive(const PROG &instruction);
    virtual void opIsTargetActive(const PROG &instruction);
    virtual void opSetFlagToTrue(const PROG &instruction);
    virtual void opSetFlagToFalse(const PROG &instruction);
    virtual void opTestFlag(const PROG &instruction);
    virtual void opMulValueWithWork(const PROG &instruction);
    virtual void opEnableScene(const PROG &instruction);
    virtual void opDisableScene(const PROG &instruction);
    virtual void opMoveRandomToWorkRegister(const PROG &instruction);
    virtual void opAddValueToWork(const PROG &instruction);
    virtual void opAddFlagToWork(const PROG &instruction);
    virtual void opSubValueFromWork(const PROG &instruction);
    virtual void opSubFlagFromWork(const PROG &instruction);
    virtual void opAndFlagWithWork(const PROG &instruction);
    virtual void opMulFlagWithWork(const PROG &instruction);
    virtual void opBranchIfLessEqual(const PROG &instruction);
    virtual void opGoto(const PROG &instruction);
    virtual void opIfSceneEnabled(const PROG &instruction);
    virtual void opSetObjAttackArea(const PROG &instruction);
    virtual void opSetPatrolAltitude(const PROG &instruction);
    virtual void opSetPatrolSpeed(const PROG &instruction);
    virtual void opSetEscortOf(const PROG &instruction);
    // NUMS[n] of the mission: a table of 32-bit little-endian values (0 when out of range)
    int32_t missionNumber(uint16_t index) const;
};
