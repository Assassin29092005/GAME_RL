# DittoAI production checklist

**Release goal.** A complete single-player Windows action adventure with an original campaign, one fully skinned hero in a fixed outfit, one recurring companion, three boss encounters, rooftop parkour, explorable buildings, checkpoint fast travel, and one rideable horse. Aim for the pacing and presentation of a polished action adventure using stylized, inexpensive assets. The existing Adaptive AI remains the defining combat mechanic.

**Planning targets.** Start with a 20–30 minute playable slice and build toward a 90–150 minute main path. Use one connected valley with three named districts, about 24–36 visible buildings, 6–8 enterable interiors, and 5–6 bells. These are working estimates to validate in the slice. Use one modular kit across the valley and reserve custom work for landmarks, the hero, the companion, and boss silhouettes.

## 0. Baseline and recovery

- [x] Push the UE 5.9 DittoAI baseline to `Assassin29092005/GAME_RL` and verify the remote commit.
- [x] Build the Unreal editor target, load the shipped policy, and reach the title screen in UE 5.9.
- [x] Restore the 18 unreadable locomotion assets from the separate UE 5.9 Game Animation Sample. Verify the package hashes and load each animation and its skeleton in Unreal. A later launch found and restored a nineteenth clip.
- [ ] Test restored motion-matching databases, resolve relevant stale pose assets, and verify a cold and warm launch.
  - [x] Verify the repaired locomotion assets and run the first two tollhouse climbs on the Game Animation Sample's Mover pawn.
  - [x] Regenerate 14 corrective poses and confirm the latest launches no longer report the repaired clip or stale Manny poses.
- [ ] Verify a clean checkout with only documented dependencies. Keep the arena, existing saves, and known-good shipped policy available as regression baselines.
  - [x] Clone the GitHub campaign commit, validate its LFS objects and policy hash, and generate project files in UE 5.9.

## 1. Story, art direction, and prototype scope

- [x] Draft an original campaign with a hero, companion, three bosses, and an ending.
- [x] Shortlist free assets and define acceptance checks for each acquisition.
- [ ] Approve the story, visual target, and hardware target. Choose a single art direction for cloth, skin, masonry, roofs, UI and effects.
  - [x] Set the current visual direction. Use worn adobe, slate roofs and amber practical lighting. Use rust red for the pump, teal for the archive and brass for Crown Lock. Use painted ledge edges to signal climbable approaches.
- [ ] Build a reference board and a small Unreal art test with one lit street, one interior, one hero close-up and one rooftop route.
- [ ] Mock up an opening sequence, companion introduction, first climb, bell activation, boss arrival, and resolution in one continuous path.
  - [x] Wire the Ashen Gate opening, Crossroads introduction, bell objectives and Sluice Ward victory into the campaign flow.

## 2. First playable slice

- [ ] Block out the Crossroads and Sluice Ward route. Include a street approach, a rooftop shortcut, a readable safe drop, two bells and the first boss courtyard.
  - [x] Start the opening at the Ashen Gate and lay out the Broken Tollhouse rooftop blockout on the road to the Crossroads.
- [ ] Build the hero's fixed look. Include a skinned face and body, eyes, hands, hair or hair cards, clothes, boots, weapons and a restrained material set. Verify deformation and outfit intersections in climb, parry, dodge, mount and close-up poses.
  - [x] Import a skinned Maren prototype and use the same fixed mesh for exploration and duels.
- [ ] Share the hero's appearance, costume, equipment, and animation scale across the exploration pawn and duel fighter. Preserve camera heading and position when handing control between them.
- [ ] Retarget the Game Animation Sample locomotion. Tune vault, mantle, landing, jump and step-down on authored traversal geometry. Prototype ladder and lateral ledge movement separately if the slice needs them.
- [ ] Give the companion a finished visible face and outfit. Implement follow, wait, contextual hints, short conversations, route catch-up, and authored positions at major scenes. Use navigation links or authored rendezvous around rooftop routes.
  - [x] Place Tavi at the Crossroads using the skinned male rig, an idle animation, and a first conversation remembered by the save.
  - [x] Exercise the first conversation, wait and follow commands in a Normal campaign flow check.
  - [x] Verify that Tavi answers the call after the first meeting. Verify that Bracken answers after the Iron Warden and can then be mounted and dismounted.
  - [ ] Playtest Tavi around interiors, slopes and rooftop shortcuts. Tune gait and rendezvous positions, and author the major cutscenes.
- [ ] Implement the first Keeper's intro, readable attack cues, defeat, retry, and progression reward. Compare scripted and adaptive behavior on the same arena and frame rules.
  - [x] Verify defeat, retry and victory transitions at the Iron Warden. Add a boss introduction and a Sluice Ward story payoff.
- [ ] Implement bell activation, checkpointing and travel between discovered bells. Test death, quit/continue, duel restrictions, safe arrival, and companion recovery.
  - [x] Add confirmed fast travel from lit map pins and stop at the active checkpoint on death or Continue.
- [ ] Package and play the slice from new game through the first boss on keyboard/mouse and gamepad. Validate the tutorial with players who have never seen the prototype.

## 3. World and transport

- [ ] Build the Crossroads hub, Sluice Ward, Lantern Quarter and Crown Lock as connected areas. Reuse the current valley roads and shrine approach logic where it fits.
  - [x] Add two enterable structures per district at Sluice Ward, Lantern Quarter and Crown Lock. Keep the main road open and reuse existing village meshes for the outer street.
- [ ] Dress houses, workshops, towers, a pumping station, market stalls, bridges and roof routes. Give enterable interiors a quest, shortcut, discovery or character beat.
  - [x] Give each district paired interiors with signs, record furniture, room-specific props and a restore task. The restore task opens a physical side passage and lights the room.
  - [x] Verify that the North Stair gate blocks the same movement before restoration and lets Maren exit after the Pump Ledger task.
- [ ] Create a modular traversal test course at production scale. Validate approach angle, ledge height, hand clearance, landing width, collision, camera clearance and recovery. Add visual markers through wear, ropes, rails and consistent ledge shapes.
  - [x] Build a service-side ascent and an elevated crossing between two buildings in each of the three districts. Use the Game Animation Sample's traversal blocks for the steps and roof lip.
  - [x] Use the Mover pawn's movement and jump inputs to reach the Sluice Ward roof from ground level. Verify the rise and landing in the rendered editor build.
- [ ] Build one horse with rigged mesh, coat, mane, tack and saddle. Implement mount, dismount, walk, trot, gallop, turn, halt and parking. Give it a stable at the hub and sensible recall at exterior travel points.
  - [x] Build a Crossroads stable and give Bracken a rounded saddle and stirrups. Pose Maren over the seat and move her with the horse's gait.
  - [x] Import Quaternius's skinned CC0 horse and validate the idle, walk and gallop clips in UE's importer. Implement checkpoint recall and ground checks for dismount.
- [ ] Test horse navigation on steep grades, bridges, narrow roads and blocked geometry. Dismount before traversal and boss entrances. Keep mounted gameplay focused on getting through the valley.
  - [x] Verify mount, movement at 610 cm/s and dismount on level ground in the rendered development build.
- [ ] Separate the last saved bell, unlocked travel destinations and quest progress in versioned saves. Migrate existing saves, surface write failures, and verify checkpoint behavior after chapter transitions. Keep keeper memory alive during fast travel within a session.
  - [x] Load a copy of a v1 save in the v2 build and verify that the saved first meeting with Tavi carries forward.
  - [x] Continue a completed v2 campaign in the v3 Shipping package and verify that Maren resumes in the Crossroads epilogue.
  - [x] Continue from a v3 save and verify that the world restores all three district passages.
  - [x] Verify that the last chapter resumes with a released brake and that the second brake completes the story.

## 4. Campaign content and combat

- [ ] Complete the three boss encounters, each with its own readable silhouette, animation cues, arena and story payoff.
  - [x] Connect the Iron Warden, Glass Curator and Registrar in story order. Verify the fight transitions and the Crown Lock ending in Normal and Adaptive AI. This flow check used debug victory commands.
- [ ] Build a small reusable set of non-boss encounters, background NPC behaviors, and three optional stories that open shortcuts or show the valley changing.
  - [x] Add two street guards per district with pursuit, an attack warning, damage, and a return to patrol. Give Maren light attacks, heavy attacks, and parries while exploring on foot.
  - [x] In Normal mode, verify light and heavy hits, a guard defeat, a parry, and damage to Maren without starting a shrine duel.
  - [ ] Tune mix of encounters, guard navigation around obstacles, attack animations and reactions, and controller balance across the campaign.
  - [x] Add and verify an optional readable record in each district. These records reveal the evacuation, the conflicting orders and the unused diversion route.
- [ ] Author dialogue triggers, subtitles, in-engine scene cameras, ambient lines and boss introductions. Record temp dialogue and test pacing before final recording.
- [ ] Finish the campaign ending, epilogue world state and credits. Allow postgame sightseeing or boss replay from the arena.
  - [x] Let the player return to the Crossroads from the ending and continue exploring. Verify the transition in the rendered build.
  - [x] Add ending credits for the DittoAI team, Epic's animation sample and Bracken's creator.
- [ ] Retain the shared 60 Hz combat core and scripted baseline. Re-run engine/simulator parity and benchmark gates whenever timing, collision, movement or available actions change. Fine-tune the policy only when those measurements warrant it.
- [ ] Test the repeat-parry weakness, habit switching, post-parry opportunities, boss tells and difficulty presets. Keep action masks and delayed observation intact.

## 5. Presentation, accessibility, and release

- [ ] Add readable animation, footstep and weapon audio, distinct boss cues, hit feedback, camera framing, lighting, signs and consistent environmental colors.
- [x] Set an initial Low preset budget of 1080p at 60 fps on the current RTX 4050 laptop. Sample frame time, hitches, VRAM, launch and package size.
  - The final Win64 Shipping executable averaged 150 FPS at the Crossroads and 172 FPS in the Warden arena over two 20-second offscreen samples at 1920 × 1080. The 95th-percentile intervals were 8.82 ms and 7.99 ms, with no sampled frames over 50 ms. Device-wide VRAM peaked at 2,891 MiB. Launch to the scheduled seven-second screenshot took 13–15 seconds. The staged folder was about 6.8 GiB.
  - [ ] Repeat on the full itinerary in a visible window with ordinary play, including cold loading and a lower-spec GPU.
- [ ] Use conventional LODs, simple collision, instancing, modest texture sizes, limited movable lights and scalable shadows. Keep the Low preset usable without expensive lighting features where possible.
  - [ ] Audit the assets loaded by path before narrowing the cook lists. The current Win64 cook pulls in showcase character meshes and 8K cliff textures. Confirm the required animations, fixed character meshes, environments and boss materials in the reduced package.
- [ ] Finish subtitles, input rebinding, camera shake and motion settings, difficulty and parry assist, map readability and controller navigation.
  - [x] Add a high-contrast, wrapped dialogue panel and a switch for the first conversation camera. The camera returns to the player on movement or interaction.
- [ ] Test a full new-game-to-credits run in both modes. Cover clean install, checkpoint upgrades, all fast travel and horse states, companion navigation, falls, every boss retry, and offline play.
  - [x] Render the ending and credits in the Win64 Shipping package in Normal and Adaptive AI using scripted boss victories and both Crown Lock brakes.
- [ ] Audit asset rights and credits, stage only required content, run automated tests, and test the Shipping package on a clean Windows PC. If sharing research data, validate the opt-in, disclosure and deletion flow.
  - [x] Build, cook and stage Win64 Shipping for local QA. Verify the staged policy hash, title screen, both campaign modes, and the opening Adaptive AI duel on the development PC.
  - [x] Start with research sharing off and verify that a new profile stays off with a research endpoint configured. Add a Gameplay toggle and retain access to previously shared results from the stats page.
  - [ ] Exercise changing consent with a separate test endpoint and verify the consent and reset flow with first-time players.
- [ ] Prepare release notes, install instructions, screenshots and a trailer from the actual Shipping build.
  - [x] Publish the website's campaign preview with two development screenshots and identify the current Windows download as the combat prototype.
  - [x] Write the [Windows campaign preview release notes and install instructions](RELEASE_NOTES.md). Capture the title, companion introduction and first boss from the Win64 Shipping build for the local preview video.

## First playable completion check

The player starts at Ashen Gate, climbs through the Broken Tollhouse, meets Tavi at the Crossroads, and rings the bell. They reach Sluice Ward via streets or rooftops, defeat the Iron Warden, and return through fast travel. Maren wears her fixed outfit during exploration and duels. Checkpoints survive a restart. The packaged slice runs on the target machine and preserves the existing fairness tests.

[Story and campaign](STORY.md) · [Asset requirements and purchasing plan](ASSET_REQUIREMENTS.md) · [Technical baseline](PROJECT_REVIEW.md)
