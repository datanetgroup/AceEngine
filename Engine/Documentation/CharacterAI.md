# Character AI in Ace 0.5

Start with two [Characters](VisualClasses.md#start-with-a-base-class) in an open level. Give one a **State Tree**. It finds the other with an **Environment Query**, remembers the last sighting on its **Blackboard** and chooses what to do next. You can try the entire workflow in a new Blank 3D project or Workshop.

## Make Scout follow Courier

1. Place two Characters about four meters apart. Name the instances `Courier` and `Scout`. Keep both at the same height. A Pawn with a movement component also works.
2. Select **Scout** in the Outliner. In **Assets** right-click a folder or empty space and choose **State Tree**. Enter `Lookout`. The editor also creates **Lookout Memory** and **Lookout Targets** in that folder.
3. Click **Assign to selection**. Check that the editor lists one agent in this level. **Esc** returns to the level. Save the level with **Ctrl+S**. Only Scout needs a tree. The starter query looks for pawns without one.
4. With Scout selected, press **F6** to simulate. Its **Details** panel shows `Root / Contact / Follow`, then `Hold` as it approaches Courier. **F7** pauses. **F8** advances one 50 ms step while paused. **Esc** stops and restores the edit world.
5. To take control, use **F5**, select Courier in the Outliner and press **F4**. Use **WASD** to move. **F4** ejects. Possessing Scout suspends its AI until you eject.

![Lookout hierarchy, selection, Blackboard and query links, and the two transitions out of Follow](Images/StateTree.png)

To watch Scout lose the target, give Courier a higher **Move speed** than Scout in the instance's class variables. Move directly away until their separation exceeds the query maximum. Eject and select Scout. Try increasing **Memory (s)** before play if you need more time to inspect Search. Starting from a fixed position, you can also shorten the query range and approach from outside it.

![Scout in a paused simulation, with the selected path, current target, distance, last sighting and memory in Details](Images/AgentDetails.png)

## Change the decisions

Double-click **Lookout** in **Assets** or click its name on Scout in **Details**. Each valid asset edit saves automatically. **Undo**, **Redo** and **Save / check** apply to the asset. Assignment and detachment belong to the level and use its undo history. Use the same tree for multiple pawns to give them the same rules and separate working memory.

| State | Starter behavior |
|---|---|
| Root | Try Contact, Search and Idle in order. |
| Contact | When a target exists, choose Observe, Follow or Hold. Losing the target sends selection back to Root. |
| Observe | Stay still while the **Can follow** key is false. |
| Follow | Move toward the target when more than 1.5 m away. The movement task also respects **Stop at (m)**. |
| Hold | Wait until the target is more than 1.75 m away. Different entry and exit distances prevent rapid switching. |
| Search | Travel to the last observed position. Reconsider the root on reacquisition or memory expiry. |
| Idle | Return to the starting position. A new target sends selection back to Root. |

Select a row to change its name, parent, entry test or task. Right-click a state to add a child or transition. **Up** and **Down** move a branch among siblings. A child with **Always** catches anything that reaches it. Move more specific children above it. Deleting a leaf also removes its incoming transitions. Undo restores them.

Selection begins at the root and tries eligible children from top to bottom until a leaf matches. A parent with no matching child fails selection. Entry tests run when a branch is selected. Use transitions to react to changes while it runs. The active path checks transitions from leaf to root, in list order within each state. The first matching transition with an eligible destination wins. One transition can fire per decision step.

Use **Transitions → + Add** to choose a destination. The initial test is **Time in state >=** one second. Change the test or number, choose a compatible key where needed and use **Up** to adjust priority. Tasks run from root to leaf each step. A later movement task with a goal takes precedence. A Bool write can affect the next decision. Time, target presence, distance, memory, Bool values, numeric thresholds and nonempty text are available as tests.

## Edit the Blackboard

Click **Lookout Memory** in the tree. Set **Can follow** to false, press **Esc** to return to the tree and **Esc** again to return to the level. Simulate again. With Courier in range, Scout should enter **Observe** and track Courier without following. Restore the key to true to resume following on the next play session.

![Blackboard defaults and the read-only memory the query maintains for each agent](Images/Blackboard.png)

Create custom Bool, Int, Float and Text keys with the buttons above the list. Runtime tasks can write Bool keys. The query supplies the target, distance, last known position and remaining memory. These values belong to the agent. Stopping play discards them. Class graph variables and Blackboard keys have independent storage.

## Preview the Environment Query

Open **Lookout Targets** from the tree. Choose **Scout** under **Preview from**. Adjust the minimum and maximum distances, the candidate type and nearest or farthest ordering. The list and top view update from the edit world. Only the preview uses the chosen origin. Each agent runs the query from its own position in play.

![Environment Query preview centered on Scout, with Courier ranked first at four meters](Images/EnvironmentQuery.png)

The query excludes its owner and includes both range boundaries. **Pawns without AI** excludes actors assigned a tree, **Other pawns** includes them and **Other actors** also includes scenery. Distances use all three world coordinates. The map projects onto XZ. The first result wins, with smaller persistent actor ID breaking equal distances. If no candidates qualify, the live target clears immediately. The last observation remains available until memory expires.

Create a standalone Blackboard or Environment Query in the same right-click menu. In the tree, use the arrows beside the linked assets to swap them. The editor checks key IDs and types. Renaming a key or moving an asset preserves its identity. The editor blocks deletion of a referenced key or companion. To remove an assigned tree, detach it in Details, save all affected levels and close tabs that still refer to it in undo history.

## Packaging and project code

Share `Content/Assets/Definitions.aceassets`, `Content/Classes/Library.aceclasses` and the level under `Content/Levels`. Cooking resolves the dependencies and stores each referenced program once in the scene. The standalone game needs no editor library of definitions. A new Blank project and Workshop support this automatically.

On a packaged Blank game with an assigned tree, run `.\AceLauncher.exe --check-ai` to print the first agent's transitions. This disposable simulation advances the agents, temporarily moves a found target away and returns it. The probe leaves the saved scene untouched. The result depends on the authored query, states and timers.

For an older custom client, add `AgentAI` to its module dependencies and include `<AgentAI/Session.h>`. Create an `Ace::AI::Session` with the play world and cooked map after Begin Play. Call `agents.Advance(seconds, player.Controlled())` each unpaused frame, or pass only the timestep if there is no possession. Keep the session local to that play world. Set `project.supportsAgents = true` in the matching editor project after wiring the client. The current Blank template shows both sides.

## Scope of the preview

This is a small-scene controller. The runtime samples candidates at 20 Hz and caps catch-up at five steps per frame. A tree can have 64 states, eight levels, eight outgoing transitions per state and 128 custom keys. Grounded pawns steer directly in XZ. They do not pathfind around obstacles. Queries currently use actor type, assignment and distance. They do not check line of sight, team visibility or reachability. Try this in an open area. RTS command rules, replay and large-scale skirmish AI have separate milestones.
