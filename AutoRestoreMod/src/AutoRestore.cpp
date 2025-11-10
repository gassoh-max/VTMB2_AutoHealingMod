#include "AutoRestore.hpp"

namespace AutoRestoreMod
{
    using namespace RC;
    using namespace RC::Unreal;

    AutoRestore::AutoRestore() {
        ModVersion = STR("1.0");
        ModName = STR("AutoRestoreMod");
        ModAuthors = STR("VTMB2 Modder");
        ModDescription = STR("Auto-restores player health");

        Output::send<LogLevel::Warning>(STR("[AutoRestoreMod] v1.0 - Initialized\n"));
    }

    AutoRestore::~AutoRestore() {
        Output::send<LogLevel::Warning>(STR("[AutoRestoreMod] Shutdown\n"));
    }

    bool AutoRestore::IsPlayerInGameWorld()
    {
        UObject* PlayerController = UObjectGlobals::FindFirstOf(STR("BP_WrestlerPlayerControllerInGame_C"));
        if (!PlayerController) return false;

        auto PawnPtr = PlayerController->GetValuePtrByPropertyNameInChain<UObject*>(STR("Pawn"));
        if (!PawnPtr || !*PawnPtr) return false;

        UObject* Pawn = *PawnPtr;
        std::wstring pawnName = Pawn->GetFullName();

        return pawnName.find(STR("BP_WrestlerTestPlayerCharacter_C")) != std::wstring::npos;
    }

    UObject* AutoRestore::GetPlayerCharacter()
    {
        if (cachedPlayer)
        {
            return cachedPlayer;
        }

        UObject* PlayerController = UObjectGlobals::FindFirstOf(STR("BP_WrestlerPlayerControllerInGame_C"));
        if (!PlayerController) return nullptr;

        auto PawnPtr = PlayerController->GetValuePtrByPropertyNameInChain<UObject*>(STR("Pawn"));
        if (!PawnPtr || !*PawnPtr) return nullptr;

        UObject* Pawn = *PawnPtr;
        std::wstring pawnName = Pawn->GetFullName();

        if (pawnName.find(STR("BP_WrestlerTestPlayerCharacter_C")) == std::wstring::npos)
        {
            return nullptr;
        }

        cachedPlayer = Pawn;
        if (DEBUG_MODE) Output::send<LogLevel::Warning>(STR("[AutoRestoreMod] PLAYER FOUND: {}\n"), pawnName);
        return cachedPlayer;
    }

    bool AutoRestore::InitializeGameFunctions()
    {
        if (cachedGetHealthFunc && cachedSetHealthFunc)
        {
            return true;
        }

        UObject* Player = GetPlayerCharacter();
        if (!Player)
        {
            if (DEBUG_MODE)
            {
                Output::send<LogLevel::Warning>(STR("[AutoRestoreMod DEBUG] InitializeGameFunctions: Player not available yet\n"));
            }
            return false;
        }

        if (DEBUG_MODE)
        {
            Output::send<LogLevel::Warning>(STR("[AutoRestoreMod DEBUG] Searching for game functions...\n"));
        }
		
        const wchar_t* setHealthPath = L"/Script/Wrestler.WrestlerUIHelperLibrary:SetHealth";
        if (auto func = UObjectGlobals::FindObject<UFunction>(nullptr, setHealthPath); func) {
            cachedSetHealthFunc = func;
            if (DEBUG_MODE) Output::send<LogLevel::Warning>(STR("[AutoRestoreMod DEBUG] Found SetHealth (direct): {} (ptr={:p})\n"), func->GetFullName(), (void*)cachedSetHealthFunc);
        }

        const wchar_t* getHealthPath2 = L"/Script/Wrestler.WrestlerCharacterBase:GetHealth";
        if (auto func = UObjectGlobals::FindObject<UFunction>(nullptr, getHealthPath2); func) {
            cachedGetHealthFunc = func;
            if (DEBUG_MODE) Output::send<LogLevel::Warning>(STR("[AutoRestoreMod DEBUG] Found GetHealth (direct): {} (ptr={:p})\n"), func->GetFullName(), (void*)cachedGetHealthFunc);
        }

        if (!cachedGetHealthFunc && !cachedSetHealthFunc) {
            if (DEBUG_MODE)
            {
                Output::send<LogLevel::Warning>(STR("[AutoRestoreMod DEBUG] Direct function lookup failed, starting full scan...\n"));
			}
            UObjectGlobals::ForEachUObject([&](UObject* obj, ...) {
                if (!obj->IsA<UFunction>()) return LoopAction::Continue;

                auto func = static_cast<UFunction*>(obj);
                std::wstring originalName = func->GetFullName();
                std::wstring searchName = originalName;
                std::transform(searchName.begin(), searchName.end(), searchName.begin(), ::towupper);

                if (searchName.find(STR("GETHEALTH")) != std::wstring::npos &&
                    searchName.find(STR("GETMAXHEALTH")) == std::wstring::npos)
                {
                    if (!cachedGetHealthFunc)
                    {
                        cachedGetHealthFunc = func;
                        if (DEBUG_MODE)
                        {
                            Output::send<LogLevel::Warning>(STR("[AutoRestoreMod DEBUG] Found GetHealth: {} (ptr={:p})\n"), originalName, (void*)func);
                        }
                    }
                }
                else if (searchName.find(STR("SETHEALTH")) != std::wstring::npos)
                {
                    if (!cachedSetHealthFunc)
                    {
                        cachedSetHealthFunc = func;
                        if (DEBUG_MODE)
                        {
                            Output::send<LogLevel::Warning>(STR("[AutoRestoreMod DEBUG] Found SetHealth: {} (ptr={:p})\n"), originalName, (void*)func);
                        }
                    }
                }

                if (cachedGetHealthFunc && cachedSetHealthFunc)
                {
                    return LoopAction::Break;
                }

                return LoopAction::Continue;
            });
        }

        if (cachedGetHealthFunc && cachedSetHealthFunc)
        {
            if (DEBUG_MODE) Output::send<LogLevel::Warning>(STR("[AutoRestoreMod] Game functions initialized successfully\n"));
            if (DEBUG_MODE)
            {
                Output::send<LogLevel::Warning>(STR("[AutoRestoreMod DEBUG] Cached pointers: GetHealth={:p} SetHealth={:p}\n"),
                    (void*)cachedGetHealthFunc, (void*)cachedSetHealthFunc);
            }
            return true;
        }

        if (DEBUG_MODE)
        {
            if (!cachedGetHealthFunc)  Output::send<LogLevel::Warning>(STR("[AutoRestoreMod DEBUG] Missing: GetHealth\n"));
            if (!cachedSetHealthFunc)   Output::send<LogLevel::Warning>(STR("[AutoRestoreMod DEBUG] Missing: SetHealth\n"));
        }

        return false;
    }

    float AutoRestore::GetPlayerHealth(UObject* PlayerCharacter)
    {
        if (!PlayerCharacter || !cachedGetHealthFunc) return -1.0f;

        struct {
            float ReturnValue;
        } Params;

        Params.ReturnValue = 0.0f;
        PlayerCharacter->ProcessEvent(cachedGetHealthFunc, &Params);

        MAX_HEALTH = Params.ReturnValue > MAX_HEALTH ? Params.ReturnValue : MAX_HEALTH;
        return Params.ReturnValue;
    }

    float AutoRestore::GetPlayerMaxHealth(UObject* PlayerCharacter)
    {
        if (!PlayerCharacter) return 66.0f;

        return MAX_HEALTH > 0.0f ? MAX_HEALTH : 100.0f;
    }

    void AutoRestore::SetPlayerHealth(UObject* PlayerCharacter, float NewHealth)
    {
        if (!PlayerCharacter || !cachedSetHealthFunc) return;

        UObject* FunctionOuter = cachedSetHealthFunc->GetOuterPrivate();
        if (!FunctionOuter) return;

        struct {
            UObject* InCharacter;
            float InNewHealth;
        } Params;

        Params.InCharacter = PlayerCharacter;
        Params.InNewHealth = NewHealth;

        FunctionOuter->ProcessEvent(cachedSetHealthFunc, &Params);
    }

    void AutoRestore::CheckAndRestoreHealth()
    {
        if (!isGameReady) return;

        try
        {
            if (!IsPlayerInGameWorld())
            {
                initialized = false;
                cachedPlayer = nullptr;
                return;
            }

            if (!initialized)
            {
                if (!InitializeGameFunctions())
                {
                    return;
                }

                UObject* Player = GetPlayerCharacter();
                if (!Player)
                {
                    return;
                }

                float currentHealth = GetPlayerHealth(Player);
                savedMaxHealth = GetPlayerMaxHealth(Player);

                if (savedMaxHealth <= 0.0f || currentHealth <= 0.0f)
                {
                    return;
                }

                if (DEBUG_MODE)
                {
                    Output::send<LogLevel::Warning>(STR("[AutoRestoreMod DEBUG] === INITIALIZATION ===\n"));
                    Output::send<LogLevel::Warning>(STR("  Initial GetHealth: {:.2f}\n"), currentHealth);
                    Output::send<LogLevel::Warning>(STR("  Initial GetMaxHealth: {:.2f}\n"), savedMaxHealth);
                    Output::send<LogLevel::Warning>(STR("[AutoRestoreMod] Player loaded! Initial health: {:.0f}/{:.0f}\n"),
                        currentHealth, savedMaxHealth);
                }

                initialized = true;
                frameCounter = 0;
                return;
            }

            UObject* Player = GetPlayerCharacter();
            if (!Player)
            {
                initialized = false;
                cachedPlayer = nullptr;
                return;
            }

            if (!testExecuted && frameCounter == 8)
            {
                float currentHealth = GetPlayerHealth(Player);
                if (DEBUG_MODE)
                {
                    Output::send<LogLevel::Warning>(STR("[AutoRestoreMod DEBUG] === TEST PHASE 1: DAMAGE ===\n"));
                    Output::send<LogLevel::Warning>(STR("  HP before damage (GetHealth): {:.2f}\n"), currentHealth);
                    Output::send<LogLevel::Warning>(STR("[AutoRestoreMod TEST] Current HP: {:.0f}/{:.0f}\n"),
                        currentHealth, savedMaxHealth);
                }

                float halfHealth = savedMaxHealth * 0.5f;
                if (DEBUG_MODE) Output::send<LogLevel::Warning>(STR("[AutoRestoreMod TEST] DAMAGING to {:.0f} (50%)...\n"), halfHealth);

                SetPlayerHealth(Player, halfHealth);

                float newHealth = GetPlayerHealth(Player);

                if (DEBUG_MODE)
                {
                    Output::send<LogLevel::Warning>(STR("  HP after SetHealth call (GetHealth): {:.2f}\n"), newHealth);
                    Output::send<LogLevel::Warning>(STR("  Expected: {:.2f}\n"), halfHealth);
                    if (newHealth == halfHealth)
                    {
                        Output::send<LogLevel::Warning>(STR("  SUCCESS: Health matches expected value!\n"));
                    }
                    else if (newHealth == currentHealth)
                    {
                        Output::send<LogLevel::Warning>(STR("  FAILURE: Health unchanged! SetHealth might not be working.\n"));
                    }
                    else
                    {
                        Output::send<LogLevel::Warning>(STR("  PARTIAL: Health changed but not to expected value.\n"));
                    }
                    Output::send<LogLevel::Warning>(STR("[AutoRestoreMod TEST] After damage: {:.0f}/{:.0f}\n"),
                        newHealth, savedMaxHealth);

                    Output::send<LogLevel::Warning>(STR("[AutoRestoreMod TEST] Waiting 3 seconds before restore...\n"));
                }

                testExecuted = true;
            }

            if (testExecuted && frameCounter == 20)
            {
                float beforeRestore = GetPlayerHealth(Player);

                if (DEBUG_MODE)
                {
                    Output::send<LogLevel::Warning>(STR("[AutoRestoreMod DEBUG] === TEST PHASE 2: RESTORE ===\n"));
                    Output::send<LogLevel::Warning>(STR("  HP before restore (GetHealth): {:.2f}\n"), beforeRestore);
                    Output::send<LogLevel::Warning>(STR("  Target HP: {:.2f}\n"), savedMaxHealth);
                    Output::send<LogLevel::Warning>(STR("[AutoRestoreMod TEST] Restoring health from {:.0f} to {:.0f}...\n"),
                        beforeRestore, savedMaxHealth);
                }

                StartHealingPlayer = true; // Use gradual healing for test
                healPrevHealth = -1.0f;
                healStableStartTime = steady_clock::now();

                float afterRestore = GetPlayerHealth(Player);

                if (DEBUG_MODE)
                {
                    Output::send<LogLevel::Warning>(STR("  HP after restore (GetHealth): {:.2f}\n"), afterRestore);
                    if (afterRestore == savedMaxHealth)
                    {
                        Output::send<LogLevel::Warning>(STR("  SUCCESS: Health fully restored!\n"));
                    }
                    else if (afterRestore == beforeRestore)
                    {
                        Output::send<LogLevel::Warning>(STR("  FAILURE: Health unchanged! SetHealth not working.\n"));
                    }
                    else
                    {
                        Output::send<LogLevel::Warning>(STR("  PARTIAL: Health changed but not fully restored.\n"));
                    }
                    Output::send<LogLevel::Warning>(STR("[AutoRestoreMod TEST] After restore: {:.0f}/{:.0f}\n"),
                        afterRestore, savedMaxHealth);
                    Output::send<LogLevel::Warning>(STR("[AutoRestoreMod TEST] Test complete! Mod will now monitor health every second.\n"));
                }
            }

            if (testExecuted && frameCounter > 28 && frameCounter % (int)healthCheckInterval == 0)
            {
                float checkHealth = GetPlayerHealth(Player);
                if (checkHealth < savedMaxHealth && checkHealth > 0.0f)
                {
                    if (DEBUG_MODE) Output::send<LogLevel::Warning>(STR("[AutoRestoreMod] Restoring: {:.0f} -> {:.0f}\n"),
                        checkHealth, savedMaxHealth);
                    //SetPlayerHealth(Player, savedMaxHealth);
                }
            }
        }
        catch (...)
        {
            Output::send<LogLevel::Warning>(STR("[AutoRestoreMod] ERROR in CheckAndRestoreHealth\n"));
        }
    }

    auto AutoRestore::on_update() -> void
    {
        if (!isGameReady)
        {
            auto World = UObjectGlobals::FindFirstOf(STR("World"));
            if (World)
            {
                isGameReady = true;
                Output::send<LogLevel::Warning>(STR("[AutoRestoreMod] World loaded, starting mod...\n"));
            }
            return;
        }

        playerCheckCounter++;
        worldCheckCounter++;

        if (playerCheckCounter >= 30)
        {
            currentlyInWorld = IsPlayerInGameWorld();
            playerCheckCounter = 0;
            if (DEBUG_MODE && !loggedPlayerInWorld)
            {
                Output::send<LogLevel::Warning>(STR("[AutoRestoreMod DEBUG] on_update: Player in game world: {}\n"),
                    currentlyInWorld ? STR("YES") : STR("NO"));
                loggedPlayerInWorld = currentlyInWorld;
            }
        }

        if (playerInGameWorld)
        {
            if (!currentlyInWorld)
            {
                playerInGameWorld = false;
                playerReadyCounter = 0;
                initialized = false;
                cachedPlayer = nullptr;
                if (DEBUG_MODE) Output::send<LogLevel::Warning>(STR("[AutoRestoreMod] Player left game world, stopping health checks\n"));
                return;
            }
            else 
            {
                if (StartHealingPlayer)
                {
                    UObject* Player = GetPlayerCharacter();
                    if (Player)
                    {
                        float currentHealth = GetPlayerHealth(Player);
                        if (healPrevHealth < 0.0f)
                        {
                            healPrevHealth = currentHealth;
                            // start stability timer when healing begins
                            healStableStartTime = steady_clock::now();
                        }

                        if (currentHealth + HEAL_STABLE_EPSILON < healPrevHealth)
                        {
                            StartHealingPlayer = false;
                            // damage detected: reset stability timer
                            healStableStartTime = steady_clock::now();
                            healPrevHealth = currentHealth;
                            if (DEBUG_MODE) Output::send<LogLevel::Warning>(STR("[AutoRestoreMod] Damage detected during healing (HP {} -> {}). Pausing healing.\n"), healPrevHealth, currentHealth);
                        }
                        else
                        {
                            if (currentHealth < savedMaxHealth)
                            {
                                float delta = GetFrameDelta();
                                float healAmount = savedMaxHealth * 0.1f * delta;
                                float newHealth = currentHealth + healAmount;
                                if (newHealth > savedMaxHealth)
                                {
                                    newHealth = savedMaxHealth;
                                    StartHealingPlayer = false;
                                }
                                if (DEBUG_MODE && newHealth < 1)
                                {
                                    Output::send<LogLevel::Error>(STR("[AutoRestoreMod] MaxHealth {}, currentHealth {}, Prev {}\n"),
                                        savedMaxHealth, currentHealth, healPrevHealth);
                                }
                                if (currentHealth == 0 && !cachedPlayer)
                                {
									// Prevent GC restart loop checking cache
                                    currentHealth = GetPlayerHealth(Player);
                                    StartHealingPlayer = false;
                                    healPrevHealth = -1.0f;
                                    testExecuted = true;
                                    return;
								}
                                SetPlayerHealth(Player, newHealth);
                                //healPrevHealth = GetPlayerHealth(Player);
								healPrevHealth = newHealth;
                                

                            }
                            else
                            {
                                StartHealingPlayer = false;
                                healPrevHealth = currentHealth;
                                // reset stability timer when healing finished
                                healStableStartTime = steady_clock::now();
                            }
                        }
                    }
                }
                else
                {
                    UObject* Player = GetPlayerCharacter();
                    if (Player)
                    {
                        float currentHealth = GetPlayerHealth(Player);
                        auto now = steady_clock::now();

                        if (healPrevHealth < 0.0f)
                        {
                            healPrevHealth = currentHealth;
                            // start the stability timer
                            healStableStartTime = now;
                        }
                        else
                        {
                            if (currentHealth + HEAL_STABLE_EPSILON < healPrevHealth)
                            {
                                // damage detected -> restart stability timer
                                healPrevHealth = currentHealth;
                                healStableStartTime = now;
                            }
                            else
                            {
                                if (std::fabs(currentHealth - healPrevHealth) <= HEAL_STABLE_EPSILON || currentHealth > healPrevHealth)
                                {
                                    // health stable or increasing -> check elapsed seconds
                                    float elapsed = std::chrono::duration<float>(now - healStableStartTime).count();
                                    if (elapsed >= HEAL_STABLE_REQ_SECONDS)
                                    {
                                        StartHealingPlayer = true;
                                        healPrevHealth = -1.0f;
                                        // reset timer
                                        healStableStartTime = now;
                                        if (DEBUG_MODE) Output::send<LogLevel::Warning>(STR("[AutoRestoreMod] Health stable for {} seconds. Resuming healing.\n"), elapsed);
                                    }
                                    else
                                    {
                                        // still waiting for required stable seconds
                                        healPrevHealth = currentHealth;
                                    }
                                }
                                else
                                {
                                    // small fluctuation outside epsilon -> restart stability timer
                                    healPrevHealth = currentHealth;
                                    healStableStartTime = now;
                                }
                            }
                        }
                    }
                }
            }

            frameCounter++;
            CheckAndRestoreHealth();
        }
        else
        {
            if (currentlyInWorld)
            {
                playerReadyCounter++;
                if (playerReadyCounter >= PLAYER_READY_DELAY_FRAMES)
                {
                    playerInGameWorld = true;
                    frameCounter = 0;
                    StartHealingPlayer = false;
                    healPrevHealth = -1.0f;
                    // reset stability timer
                    healStableStartTime = steady_clock::now();
                    if (DEBUG_MODE) Output::send<LogLevel::Warning>(STR("[AutoRestoreMod] Player confirmed in game world after {} frames. Starting health checks.\n"), PLAYER_READY_DELAY_FRAMES);
                    CheckAndRestoreHealth();
                }
            }
            else
            {
                playerReadyCounter = 0;
            }
        }
    }
}