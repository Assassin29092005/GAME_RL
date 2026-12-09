# DittoAI production checklist

**Release goal.** A complete single-player Windows action adventure with an original campaign, one fully skinned hero in a fixed outfit, one recurring companion, three boss encounters, rooftop parkour, explorable buildings, checkpoint fast travel, and one rideable horse. Aim for the pacing and presentation of a polished action adventure using stylized, inexpensive assets. The existing Adaptive AI remains the defining combat mechanic.

**Planning targets.** Start with a 20–30 minute playable slice and build toward a 90–150 minute main path. Use one connected valley with three named districts, about 24–36 visible buildings, 6–8 enterable interiors, and 5–6 bells. These are working estimates to validate in the slice. Use one modular kit across the valley and reserve custom work for landmarks, the hero, the companion, and boss silhouettes.

## 0. Baseline and recovery

- [x] Push the UE 5.9 DittoAI baseline to `Assassin29092005/GAME_RL` and verify the remote commit.
- [x] Build the Unreal editor target, load the shipped policy, and reach the title screen in UE 5.9.
- [ ] Obtain a verified copy of the matching Game Animation Sample. Restore the 18 unreadable locomotion assets listed in the prior review. Compare source UE versions and asset paths before migrating.
- [ ] Test restored motion-matching databases, resolve relevant stale pose assets, and verify a cold and warm launch.
- [ ] Verify a clean checkout with only documented dependencies. Keep the arena, existing saves, and known-good shipped policy available as regression baselines.

## 1. Story, art direction, and prototype scope

- [x] Draft an original campaign with a hero, companion, three bosses, and an ending.
- [x] Shortlist free assets and define acceptance checks for each acquisition.
- [ ] Approve the story, visual target, and hardware target. Choose a single art direction for cloth, skin, masonry, roofs, UI and effects.
- [ ] Build a reference board and a small Unreal art test with one lit street, one interior, one hero close-up and one rooftop route.
- [ ] Mock up an opening sequence, companion introduction, first climb, bell activation, boss arrival, and resolution in one continuous path.

## 2. First playable slice

- [ ] Block out the Crossroads and Sluice Ward route. Include a street approach, a rooftop shortcut, a readable safe drop, two bells and the first boss courtyard.
- [ ] Build the hero's fixed look. Include a skinned face and body, eyes, hands, hair or hair cards, clothes, boots, weapons and a restrained material set. Verify deformation and outfit intersections in climb, parry, dodge, mount and close-up poses.
- [ ] Share the hero's appearance, costume, equipment, and animation scale across the exploration pawn and duel fighter. Preserve camera heading and position when handing control between them.
- [ ] Retarget the Game Animation Sample locomotion. Tune vault, mantle, landing, jump and step-down on authored traversal geometry. Prototype ladder and lateral ledge movement separately if the slice needs them.
- [ ] Give the companion a finished visible face and outfit. Implement follow, wait, contextual hints, short conversations, route catch-up, and authored positions at major scenes. Use navigation links or authored rendezvous around rooftop routes.
- [ ] Implement the first Keeper's intro, readable attack cues, defeat, retry, and progression reward. Compare scripted and adaptive behavior on the same arena and frame rules.
- [ ] Implement bell activation, checkpointing and travel between discovered bells. Test death, quit/continue, duel restrictions, safe arrival, and companion recovery.
- [ ] Package and play the slice from new game through the first boss on keyboard/mouse and gamepad. Validate the tutorial with players who have never seen the prototype.

## 3. World and transport

- [ ] Build the Crossroads hub, Sluice Ward, Lantern Quarter and Crown Lock as connected areas. Reuse the current valley roads and shrine approach logic where it fits.
- [ ] Dress houses, workshops, towers, a pumping station, market stalls, bridges and roof routes. Give enterable interiors a quest, shortcut, discovery or character beat.
- [ ] Create a modular traversal test course at production scale. Validate approach angle, ledge height, hand clearance, landing width, collision, camera clearance and recovery. Add visual markers through wear, ropes, rails and consistent ledge shapes.
- [ ] Build one horse with rigged mesh, coat, mane, tack and saddle. Implement mount, dismount, walk, trot, gallop, turn, halt and parking. Give it a stable at the hub and sensible recall at exterior travel points.
- [ ] Test horse navigation on steep grades, bridges, narrow roads and blocked geometry. Dismount before traversal and boss entrances. Keep mounted gameplay focused on getting through the valley.
- [ ] Separate the last saved bell, unlocked travel destinations and quest progress in versioned saves. Migrate existing saves, surface write failures, and verify checkpoint behavior after chapter transitions. Keep keeper memory alive during fast travel within a session.

## 4. Campaign content and combat

- [ ] Complete the three boss encounters, each with its own readable silhouette, animation cues, arena and story payoff.
- [ ] Build a small reusable set of non-boss encounters, background NPC behaviors, and three optional stories that open shortcuts or show the valley changing.
- [ ] Author dialogue triggers, subtitles, in-engine scene cameras, ambient lines and boss introductions. Record temp dialogue and test pacing before final recording.
- [ ] Finish the campaign ending, epilogue world state and credits. Allow postgame sightseeing or boss replay from the arena.
- [ ] Retain the shared 60 Hz combat core and scripted baseline. Re-run engine/simulator parity and benchmark gates whenever timing, collision, movement or available actions change. Fine-tune the policy only when those measurements warrant it.
- [ ] Test the repeat-parry weakness, habit switching, post-parry opportunities, boss tells and difficulty presets. Keep action masks and delayed observation intact.

## 5. Presentation, accessibility, and release

- [ ] Add readable animation, footstep and weapon audio, distinct boss cues, hit feedback, camera framing, lighting, signs and consistent environmental colors.
- [ ] Set an initial Low preset budget of 1080p at 60 fps on the current RTX 4050 laptop. Measure frame time, hitches, VRAM, loading and package size. Treat lower-spec targets as provisional until hardware is selected.
- [ ] Use conventional LODs, simple collision, instancing, modest texture sizes, limited movable lights and scalable shadows. Keep the Low preset usable without expensive lighting features where possible.
- [ ] Finish subtitles, input rebinding, camera shake and motion settings, difficulty and parry assist, map readability and controller navigation.
- [ ] Test a full new-game-to-credits run in both modes. Cover clean install, checkpoint upgrades, all fast travel and horse states, companion navigation, falls, every boss retry, and offline play.
- [ ] Audit asset rights and credits, stage only required content, run automated tests, and test the Shipping package on a clean Windows PC. If sharing research data, validate the opt-in, disclosure and deletion flow.
- [ ] Prepare release notes, install instructions, screenshots and a trailer from the actual Shipping build.

## First playable completion check

The player starts in the Crossroads, meets the companion, reaches the Sluice Ward via streets or rooftops, lights a bell, defeats the Warden, and returns through fast travel. The hero has their fixed visible look in exploration and combat. Checkpoints survive a restart. The packaged slice runs on the target machine and preserves the existing fairness tests. Build the remaining campaign once this loop works end to end.

[Story and campaign](STORY.md) · [Asset requirements and purchasing plan](ASSET_REQUIREMENTS.md) · [Technical baseline](PROJECT_REVIEW.md)
