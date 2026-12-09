# DittoAI project review

## Core concept

DittoAI is an Unreal Engine C++ action game and an experiment in adaptive combat. You explore a valley and challenge three shrine keepers. Normal mode uses scripted opponents. Adaptive AI mode uses one trained recurrent policy for all three keepers. The research question is whether a boss can discover a player's habits during a run, change its moves when the player changes tactics, and do so under the same combat rules as the scripted opponent.

The team trained the keeper offline against simulated players. During play its parameters stay frozen. A gated recurrent unit (GRU) and a short history of perceived exchanges carry information from one duel to the next. A separate insight score adjusts the keeper's skill, sampling temperature, and spacing between attack strings for the next fight. The notebook and READ banner make some of the keeper's predictions visible. This gives the player a reason to vary a successful tactic and gives the project a way to measure that adaptation.

## How the game is put together

| System | Implementation |
|---|---|
| World and progression | `L_Hellwalker` starts the native open-world game mode. It generates the valley, places bells and shrines, spawns the explorer, and hands control to the duel subsystem when the player challenges a keeper. Clearing the first two keepers opens the final shrine. `L_Arena` is the standalone duel map. |
| Traversal and presentation | The explorer uses Game Animation Sample assets and Mover for traversal. Unreal handles input, cameras, animation, visual and audio feedback, menus, and the valley map. The C++ game mode owns progression and the save interface. |
| Combat core | `HWCore` owns attacks, frame data, chains, stance and weapon changes, guard, parry, ghoststep, health and sha-chi. It advances the duel at 60 simulation steps per second. Unreal maps those rules onto world movement, collision and animation. The standalone simulator and native training DLL compile the same core. |
| Keeper decisions | The duel subsystem selects the script in Normal mode and loads the shipped `.hwrl` policy for Adaptive AI. If the model is missing or unusable it can fall back to the script. The classic tally-based brain is a simulator benchmark. |
| Perception and fairness | The keeper sees its own current state and player state delayed by 6–16 simulation frames depending on skill. This includes position, movement, stance, weapon, and visible commitments. The keeper acts at legal decision points, roughly every 6–12 frames when eligible. Masks limit legal moves, range, attack chains, and grab and killer cooldowns. |
| Keeper identity and difficulty | Warden favors pressure and guard breaks, Sage favors feints and evasion, and Returned favors predicted counters. Identity and skill are inputs to the network. Game-side difficulty also scales keeper health damage and parry-assist slowdown. |
| Session state | Recurrent memory, exchange history, notebook, and insight carry across the current play session. World progress and user settings use separate save systems. The in-game notebook shows predicted answers, observed replies, and prediction statistics. |
| Research pipeline | The game emits fight records and can share anonymized statistics with Firebase. The website provides downloads, profiles, the leaderboard, and research information. Its mock backend supports local testing. The web contract documents data fields and schema versions. |

[Gameplay and controls](README.md) · [Combat design](PLAN.md) · [Adaptive AI internals](RL/DESIGN.md) · [Telemetry contract](web/CONTRACT.md)

The policy's 107 observations describe the keeper's current state, the delayed player's state, and context such as distance, velocity, frame advantage, fight index, recent swing rate, keeper identity, and skill. Each of the 32 history tokens records the keeper's action class, the player's response, the outcome, damage exchange, response timing, and whether the player bit on a feint. The auxiliary head estimates the player's response conditional on the selected action. For a clean hit, the READ banner requires a correct prediction at 55% confidence or higher.

The game sets health damage to 60%, 75%, 85%, or 90% of base for Easy, Normal, Hard, and Hellwalker respectively. Adaptive AI's insight grows or falls after each fight as prediction accuracy moves between reference points of 40% and 70%. A fresh keeper samples its actions at temperature 2.5 and takes up to 3.5 seconds between attack strings. The corresponding effects fade out at insight 0.7 and 0.6. These are gameplay controls layered on top of the frozen policy. [Difficulty and insight](README.md#difficulty)

## How the keeper was trained

1. **Verify that a policy can learn.** The `rl1_v2` sanity run used feed-forward PPO, one habitual opponent at skill 0.8, one fight per episode, 1,024 environments, and a 20 million decision budget. The production keeper started a separate recurrent run from random initialization.
2. **Train on varied opponents.** The `rl2_keepers` run used CUDA PyTorch and a vectorized C++ training environment. An episode is a session of one to four fights. PPO propagates rewards across fight boundaries so learning an opponent in one fight can pay off in the next. The curriculum uses bots with different reactions, timing, movement and habits, with higher-variance opponents entering as performance improves.
3. **Train against players that change.** Procedural habit players sample action probabilities from Dirichlet distributions, from concentrated preferences to near-random behavior. The four concentration ranges are 0.05–0.2, 0.2–1, 1–5, and 5–50. Depending on the group, 10–35% switch habits after 15–60 keeper swings. About 35% of habit players update their responses from the results of exchanges. Keeper identity is sampled uniformly. Keeper skill is 1 in half the sessions and uniform from 0 to 1 in the rest.
4. **Find and train against weaknesses.** At league checkpoints, two player-side policies each train for 40 million decisions against a frozen keeper, using 2,048 environments. They then join the opponent population. The initial billion-decision run used rounds at 30%, 50%, 70%, and 85%. Seven rounds supplied fourteen opponents across the production training history.
5. **Fine-tune for the shipped combat rules.** The initial one billion decisions and two fine-tunes produced the 1.17 billion keeper. When the parry window widened from 8 to 12 frames and the keeper gained a 45-frame post-stagger attack lockout, the team resumed training under those rules to roughly 1.28 billion decisions. The final run resumed from that checkpoint and added two league rounds. Its last metrics row records **1,450,180,608 decisions at iteration 2,766**.
6. **Export and ship.** The model is exported as `.hwrl` and evaluated in the simulator. The game loads the file from `Content/HellwalkerRL/RL` and runs its own C++ forward pass. The shipped file and the local `keeper_1p45e9.hwrl` export share SHA-256 `4eda12254db7ae3ce0223ed6d67a8cc2846f9c4797369d8de700a72e2a6aa3a9`. ONNX is used for interoperability and parity checks.

### Parameters for the shipped run

Values below come from `RL/runs/rl2_newrules2/config_resume_002450.json` on this PC. Earlier stages have their own settings. The initial learning rate and entropy values are schedule endpoints. A resumed run continues its current schedule rather than restarting it.

| Parameter | Value |
|---|---|
| Algorithm and seed | Action-masked recurrent PPO with GAE, seed 1, CUDA PyTorch, native DLL environment |
| Batch and updates | 4,096 environments × 128 decisions per rollout, 524,288 decisions per iteration, 32-step recurrent sequences, 4 epochs, 8 minibatches |
| Network | 107 observations, two 256-unit tanh layers, 32 exchange tokens with 6 fields, 32-dimensional token embeddings, 256-unit GRU |
| Outputs | 23 actions (22 moves and wait), scalar critic value, action-conditioned prediction over 12 player response classes |
| PPO and GAE | Discount 0.995, GAE trace decay 0.95, PPO clip 0.2, normalized advantages. Value clipping and KL early stopping were disabled. |
| Optimizer | Adam epsilon 0.00001, learning rate 0.0003 → 0.00003, gradient norm cap 0.5, TF32 disabled |
| Loss weights | Value loss 0.5, prediction cross-entropy 0.1 where labelled, entropy bonus 0.01 → 0.001 |
| Reward | Player damage dealt divided by tuned player max health, minus keeper damage taken divided by tuned keeper max health, plus 1 on a win, minus 1 on a loss, and zero terminal bonus on timeout. Style shaping adds small bonuses. Rewards are normalized by the running return standard deviation and clipped to ±10. |
| Style bonuses | Warden +0.03 per player guard break and +0.006 per qualifying blocked swing. Sage +0.02 per feint bite and +0.012 per qualifying evade. Returned +0.04 per successful READ counter. Style scale 1.0. |
| Aggression constraint | 66 swings/min target at maximum skill, 30-second rolling window, first 15 seconds exempt. The trainer subtracts the weighted shortfall cost. Cost budget 0.003, multiplier update rate 0.05, fine-tune starting floor 1.0, maximum 10. |
| Opponent blend and timeout | In the final run, 12% of sessions sample league opponents once registered. The reference-bot probability is 0.40 among the remaining sessions. Fights cap at 180 simulated seconds. |
| Checkpoints and evaluation | Save every 25 iterations, read test every 50, benchmark gate every 100. Local training logs and checkpoints are ignored by Git. |

[Trainer](RL/train.py) · [PPO implementation](RL/ppo_rnn.py) · [Network](RL/model.py) · [Reward and rollout environment](RL/native/HWRLEnv.cpp) · [Observation and action contract](RL/DESIGN.md)

## What the evidence shows

- The saved B0 benchmark reports that all three keepers passed the scripted-baseline aggression, damage, masher, and damage-exchange gates. B0 measures the simulator matchups described in the report. [Model evaluation](RL/reports/keepers_1p45e9.md)
- In the held-out pure-habit test, Dodge Left drew the left sweep on 53% of attacks 21–60. Group move-mix divergence increased from 0.15 to 0.63 bits, and hit rate after a habit switch went from 0.38 before the switch to 0.27 immediately after and 0.40 after recovery. The population-average switch and reading-specificity gates still miss their targets. [Results and limits](README.md#results--the-shipped-keeper)
- Repeat parry and heavy punish remains a weakness. A fresh adversarial player won about 99% against the shipped keeper. The final league rounds improved its damage exchange from 12.5 to 3.5 in the recorded evaluations. The strongest pure parry bots still win nearly every fight in the tested Normal insight arc. [Model evaluation](RL/reports/keepers_1p45e9.md) · [Insight results](README.md#difficulty)
- Existing engine-to-simulator parity used an earlier keeper and predated some combat changes. The movement fix reduced discrepant metrics substantially. A new parity run would establish how closely UE 5.9 and the final model match today. [Parity methodology](RL/reports/parity.md)

## UE 5.9 migration and branding

- The project descriptor on this PC had the UTF-16 LE byte-order mark `FF FE`. Unreal Build Tool expected UTF-8 and failed before processing modules. The descriptor is now UTF-8 without a byte-order mark and targets 5.9.
- The title screen, window title, project metadata, README, and website identify the game as **DittoAI**. The project filename `HellwalkerRL.uproject`, Unreal module and package paths, save identifiers, and downloadable executable name keep their existing identifiers so copied content and releases still resolve. The website change is in the repository.
- Windows Unreal helper scripts discover the UE 5.9 installation. Set `HW_UE` to the installation root for a custom location. The two C++ targets retain the 5.8-compatible build settings under the 5.9 toolchain, including compilation of the existing test folder.
- The copied Python 3.11 environment pointed at the college account. Its local launcher was refreshed against this PC's Python 3.11.9, preserving the installed packages. PyTorch 2.11.0 with CUDA 12.8, NumPy, ONNX, ONNX Runtime, and TensorBoard imported successfully, and PyTorch detected CUDA.
- UE 5.9 generated project files, built the editor target, and ran 69 Unreal automation tests with zero failures and two tests reporting warnings. The 37 standalone core tests, trainer self-tests, PyTorch/C++/ONNX parity suite, and 112 local mock website checks passed.
- A rendered DX12 launch loaded the 256-unit recurrent policy, opened the DittoAI window, and reached the title menu on `L_Hellwalker`. The first launch took about five minutes on this PC while UE 5.9 compiled shaders and rebuilt asset caches. The existing Windows release was not repackaged during this review.

### Asset issues on the copied workspace

The UE asset scan originally rejected 18 copied Game Animation Sample animations in `Content/Characters/UEFN_Mannequin/Animations/Run` for an invalid Unreal package tag. The affected files use the `M_Relaxed_Run_Spin_*`, `M_Relaxed_Run_Start_*`, and `M_Relaxed_Run_Stop_*` names. All 18 were restored from the separate UE 5.9 sample and loaded in Unreal with their skeletons. The original package copies and source hashes are recorded under `Saved/AssetRepair`. Git ignores the sample content.

A campaign smoke test found one additional invalid end tag in `M_Relaxed_Run_Spin_RL_B_Rfoot`. It was restored from the UE 5.9 sample and verified by SHA-256. Fourteen Manny corrective poses were regenerated with UE's update-from-source operation. The regeneration preserved each pose list and additive base pose. Original asset copies are under `Saved/AssetRepair`. The remaining legacy Wukong rig reference needs a dependency audit. The bindings test exercised the fallback for conflicting saved bindings.

The reported `ProjectVisualizer` XML warning comes from the user's global UBT configuration. The Wasm SDK notice is for a platform outside the Windows build. UBT completed project generation and Win64 compilation after the descriptor fix.

The UE 5.9 Shipping target shares build products with UnrealGame. Set the game target to V8 build defaults to match UnrealGame's test-folder policy. The editor target retains the settings used by the project automation suite.

## Prioritized fixes and improvements

| Priority | Change | Acceptance check |
|---|---|---|
| 1 | Check copied content before cooking and playtest start, stop, and spin transitions on the restored locomotion packages. | Unreal indexes every restored animation and the three transition families behave as intended in play. |
| 1 | Establish a UE 5.9 release check. Build the Win64 game target, run tests, cook both maps, and test the package on a clean Windows PC. Check traversal, all three duels, Save/Continue, both modes, and asset and policy loading. Record which engine build and asset packs were used. | A fresh machine reaches the title, starts both modes, and completes a run with the shipped model and expected presentation. |
| 1 | Version the training inputs. Commit the shipped run's resolved, path-independent configuration and dependency manifest. Record the model hash, source commit, seed, simulator and model layout versions, checkpoint lineage, and training metrics with each release. | A second machine can reproduce a short training run and verify the exact released model and evaluation inputs. |
| 1 | Fix the parry-and-punish weakness through measurement. Add focused league opponents that vary parry timing, recovery punish, and switches away from parry. Track each identity's guard and ghoststep choices during the post-parry pause. Preserve the player's parry window and recovery reward as regression gates. | A fresh held-out adversary earns a lower exchange without lowering the existing B0 gates or eliminating the player's punish opportunity. |
| 1 | Re-run engine/simulator parity with the shipped model, current combat rules, and UE 5.9. Include matching seeds, movement and collision, parry timing, and first-action windows for scripted and Adaptive AI modes. | Paired reports quantify differences by matchup and identify remaining contact or movement discrepancies. |
| 2 | Isolate the value of adaptation. Compare the shipped policy with the same weights with hidden state reset, the classic model, and the script. Include strong habits, changing habits, random and learning opponents, multiple seeds, and confidence intervals. | Report changes in counter choice and recovery after a switch alongside overall difficulty. |
| 2 | Run the planned human playtest. Counterbalance mode order, hold difficulty and assist constant for matched comparisons, and collect fairness, perceived adaptation, and fight outcomes. Validate consent and deletion behavior. | The report distinguishes what participants felt from what combat logs measured and records sample size and uncertainty. |
| 2 | Make large asset dependencies reproducible. Record Fab pack versions and acquisition paths, add a preflight for gameplay-critical assets, and verify staged media and model files during release packaging. | A clean checkout reports missing required packs before the editor build or cook and clearly distinguishes optional fallback assets. |
| 2 | Make failures visible. Add a clear indicator when Adaptive AI falls back to the script, log failed save writes, and preserve data when loading an unsupported save version. Guard the New Game erase call with the same no-save flag used for writes. Test old saves and corrupt or absent policies. | A tester can tell which brain ran, run a no-save smoke test without touching existing progress, and recover from a failed save or invalid model. |
| 3 | Adopt UE 5.9 include ordering and build defaults in a dedicated change. Explicitly retain test compilation when switching to V8. Address project-owned warnings and record engine-side warnings separately. | Editor, game target, headless tests and Shipping cook pass with the new settings. |
| 3 | If public distribution should use `DittoAI.exe`, migrate the build target and release tooling together. Track the implications for install layout, save discovery, download instructions, and compatibility with packaged assets. | The release archive, installer instructions, title and executable agree, and an existing player can still find their progress. |
