# DittoAI release audit

Scope is the Windows campaign preview and the public stats site. The [production checklist](PRODUCTION_CHECKLIST.md) tracks the full release.

| Area | Available in the preview | Remaining work |
| --- | --- | --- |
| Personal stats | Pause or title → Open my stats page links the browser to the anonymous game profile. It shows duel totals, per-keeper results, predictions and the keeper's notebook. N opens the notebook in the game. | Verify the packaged opt-in, upload, link and reset arc with a first-time player on a separate production test profile. |
| Other players | Each consenting game profile can link its own browser. Eligible fights need a configured, reachable backend. Normal duels can contribute fight results. Adaptive AI duels can also contribute predictions. | Confirm live onboarding for a fresh Windows install. |
| Taunts | The Iron Warden, Glass Curator and Registrar each have two subtitle taunts during their campaign duels. | Add recorded lines and more context-sensitive delivery. |
| Locomotion | Maren uses Game Animation Sample motion matching. Tavi and patrol guards use idle and walk clips. Bracken has idle, walk and gallop. Market vendors idle. Keepers use their existing combat movement sets. | Actor-by-actor animation pass, including guard attacks, rider transitions, vendor activity and companion navigation. |
| Settlements | The Crossroads has market stalls, vendors, houses, posts, props and grass. Six district interiors have records or restore tasks. | Civilian schedules, populated districts, shop interactions and final environment art. |
| Parkour | Maren can jump, vault and mantle at authored obstacles. The Broken Tollhouse and three districts have marked routes. The Sluice Ward climb was exercised in the packaged game. | General wall scaling, ledge shimmy and a full traversal pass between rooftops and along both routes in every district. |
| Street combat | Two patrol guards per district roam, pursue and attack. Maren can fight them on foot using light and heavy attacks and a parry. | Add encounter variety, group coordination and final animations and balance. |
| Adaptive strategy | Adaptive AI carries recent exchanges and recurrent memory across the current session. It can counter repeated guard, movement and attacks and adapt when responses change. Normal mode uses scripts. | The keeper infers combat behavior from inputs and outcomes. Dedicated labels for aggression, counterplay and hit-and-run still need defined measures and validation. |
| Story and progress | The campaign has three keepers, both Crown Lock brakes and an epilogue. Pause → Campaign progress shows main objectives, defeated keepers, brakes, bells and passages. | Finish dialogue, scene direction and human playthroughs. |
| Effects and audio | Niagara effects, combat impact sounds, street attack and parry cues, and a temporary fight soundtrack. | Final music, voice, environmental ambience and audio mix. |
| Implementation | Native C++ owns world generation, combat, AI, saves, menus and telemetry. Unreal Blueprints and assets provide the Game Animation Sample explorer, animation graphs, camera setup and traversal blocks. | Finish asset provenance and clean-checkout documentation. |
| GitHub distribution | The repository carries the source and supported project assets. The release tooling packages the Windows Shipping build with a launcher, runtime installer and checksums. | Publish as a full release after clean-PC and controller runs, asset review and the remaining content gates. |
