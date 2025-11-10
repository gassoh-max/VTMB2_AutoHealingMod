#include <DynamicOutput/Output.hpp>
#include <Mod/CppUserModBase.hpp>
#include <Unreal/UObjectGlobals.hpp>
#include <Unreal/UObject.hpp>
#include <Unreal/UFunction.hpp>
#include <algorithm>
#include <cmath>
#include <string>
#include <chrono>

namespace AutoRestoreMod
{
    using namespace RC;
    using namespace RC::Unreal;
    using namespace std::chrono;

    constexpr bool DEBUG_MODE = false;

    class AutoRestore : public CppUserModBase {
    private:
        bool isGameReady = false;
        int frameCounter = 0;
        bool initialized = false;
        int worldCheckCounter = 0;
        int playerCheckCounter = 0;
        bool testExecuted = false;
        bool loggedPlayerInWorld = false;
        bool StartHealingPlayer = false;
        bool checkedMod = false;

        steady_clock::time_point lastFrameTime = steady_clock::now();

        float savedMaxHealth = 0.0f;
        float healthCheckInterval = 30; // frames
        float MAX_HEALTH = 0.0f;

        UObject* cachedPlayer = nullptr;
        UFunction* cachedGetHealthFunc = nullptr;
        UFunction* cachedSetHealthFunc = nullptr;

        // Avvio controllato dopo che il player è in game world
        bool playerInGameWorld = false;
        int playerReadyCounter = 0;
        static constexpr int PLAYER_READY_DELAY_FRAMES = 20;
        bool currentlyInWorld = false;

        // Logica guarigione graduale + rilevamento combattimento
        float healPrevHealth = -1.0f;
        static constexpr int HEAL_STABLE_REQUIRED_FRAMES = 20;
        static constexpr float HEAL_STABLE_EPSILON = 0.01f;

		static constexpr int HEAL_STABLE_REQ_SECONDS = 5;
		steady_clock::time_point healStableStartTime = steady_clock::now();

    public:
        AutoRestore();
        ~AutoRestore() override;

        // Core logic
        bool IsPlayerInGameWorld();
        UObject* GetPlayerCharacter();
        bool InitializeGameFunctions();

        float GetPlayerHealth(UObject* PlayerCharacter);
        float GetPlayerMaxHealth(UObject* PlayerCharacter);
        void SetPlayerHealth(UObject* PlayerCharacter, float NewHealth);

        void CheckAndRestoreHealth();

        // CppUserModBase override
        auto on_update() -> void override;

        float GetFrameDelta()
        {
            auto now = steady_clock::now();
            float delta = duration<float>(now - lastFrameTime).count();
            lastFrameTime = now;
            if (delta < 0.001f) delta = 0.001f;
            if (delta > 0.1f) delta = 0.1f;
            return delta;
        }
    };
}