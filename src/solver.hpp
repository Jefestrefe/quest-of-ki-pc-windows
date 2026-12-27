#pragma once
#include "game.hpp"
#include <cstdint>
#include <filesystem>
#include <string>
#include <vector>
namespace ki {
using InputMask=std::uint8_t;
struct InputRun { InputMask mask=0; int frames=0; };
enum class SolveStatus { Completed, CompletedSpecial, FailedBudget, Unsupported, ReplayMismatch };
struct SolverOptions {
    int maxMilliseconds=6000;
    int maxBranches=120000;
    int maxFrontier=384;
    int maxFrames=5000;
    bool seekUtilityChests=false;
    bool preciseGuidance=false; // alternate pass: exact contact seeds, tighter clearance
    bool diversify=false;       // targeted V3 pass: checkpoints + spatial diversity
    bool segmented=false;       // V4: ordered real treasure/key/door phases
    bool focused=false;         // V5: staged prefix continuation and progress milestones
    bool continuation=false;    // V6: external KIR prefix, observed geometric route
    bool safeArrival=false;     // V7: prove a viable input tail at milestone
    bool waypoints=false;       // V9: lower detours and real utility chests
    int resumePhase=0;
    std::vector<std::vector<InputRun>> resumePrefixes;
};
struct SolveResult {
    int floor=0;
    SolveStatus status=SolveStatus::FailedBudget;
    std::string reason;
    int branches=0, simulatedFrames=0, replayFrames=0;
    bool keyReached=false, replayVerified=false;
    int bestDistance=-1, timeAtClear=-1;
    std::vector<int> unsupportedTypes;
    int phaseIndex=0,phaseCount=0,bestX=0,bestY=0,bestVX=0,bestVY=0,bestState=0,bestRecover=0,bestTime=-1,bestEffects=0;
    bool bestGrounded=false;
    std::vector<InputRun> partialReplay; // diagnostics only; not a completed route
    std::vector<std::vector<InputRun>> checkpointReplays;
    std::vector<InputRun> replay;
};
InputMask encode(const Controls& c) noexcept;
Controls decode(InputMask m);
std::vector<InputRun> compressInputs(const std::vector<InputMask>& input);
int replayLength(const std::vector<InputRun>& input);
void writeReplay(const std::filesystem::path& path,int floor,const std::vector<InputRun>& input);
std::vector<InputRun> readReplay(const std::filesystem::path& path,int& floor);
const char* solveStatusName(SolveStatus status) noexcept;
SolveResult solveFloor(const Game& initial,const SolverOptions& options={});
bool verifyReplay(const Game& initial,const std::vector<InputRun>& replay,int& timeAtClear,std::string& reason);
} // namespace ki


