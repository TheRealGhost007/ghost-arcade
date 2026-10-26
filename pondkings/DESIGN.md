# Pond Kings: design

Agreed with the owner on 2026-10-21 and 2026-10-22.

## The game

Kids in a small frozen town. You and your friends start on the pond and play
your way up through the town rink to the big arena, five a side, with
arcade controls. Its world is its own: no crossover with the other arcade
games, and its own look and music instead of the arcade's house style. It
lives in the ghost-arcade repo and can start from Ghost Launcher.

- **The pond:** no goalies, low narrow nets, snowbanks that swallow loose
  pucks, wrist shots only, snow that slows the ice, a shovel break between
  periods.
- **The town rink:** boards and glass, goalies, slapshots, a tractor
  resurfacing the ice.
- **The arena:** lights, horn, replays on the big screen.
- **Your crew:** five kids in three builds (quick, balanced, big, quick, big). Each win
  signs a player from the beaten team, with a signature move. Rivals
  remember.
- **Modes:** Journey (pond to arena), Quick game, Daily pond, Shootout,
  Head to head.

## Multiplayer, in three layers

1. **Couch:** co-op (friends on your crew against the computer, drop in and
   out) and versus on one screen, up to four players. *Milestone 1.*
2. **Online with friends:** room codes, rollback netcode (only button
   presses cross the network), the existing Supabase project to hand out
   codes and introduce the two machines, a relay when a direct connection is
   blocked. Opt-in, fixed-size messages only, friends-only codes.
3. **Rival crews:** your crew and your habits uploaded; friends meet it in
   their Journey, played by the computer the way you play.

## The groundwork online play needs, kept from line one

- The simulation (game.c, ai.c) uses no floating point: 16.16 fixed point
  (fixed.h), so the same presses give the same game on every machine.
- Button presses are the only input: a direction byte and three buttons per
  player per tick (PadInput). Computer players are worked out inside the
  step from the state and the game's own random stream.
- The whole state is one plain struct (Game): a copy saves it, a copy back
  restores it; Game_Hash fingerprints it for desync checks.
- The core takes up to four players' input from the start.
- tests/test_main.c proves it: identical games tick for tick, a save,
  replay and restore that lands on the same game, and a hash that notices a
  changed press.

## Milestone 1: the pond with couch play (built 2026-10-22, v0.1.0)

The rules core and the computer players; up to four players on pads and a
split keyboard; co-op and versus; drop in and drop out; faceoffs as a timing
duel; one-timers; body and poke checks; switching skater; snowbanks and the
shovel break; the night-time town, the pond and the skaters; menus, pause
and results; sounds and its own music theme (a swung jig in the shared
synth, so Chipforge can give it your own songs too).

## Everything else (built 2026-10-22, v1.0.0)

- **Venues:** each venue's ice is data (Ice: size, corner radius, nets,
  boards or snowbanks, goalies, slapshots, snow). The rinks are a little
  narrower with tighter corners and wider nets than the pond.
- **Goalies:** three styles (scrambler, butterfly, poker) with their own
  reach, depth and speed; a reaction delay by difficulty; rebounds; a slow
  puck held and played out again (no whistle: see Five a side below).
  Saves are counted.
- **Slapshots:** hold Shoot to wind up (about two thirds of a second to
  full), release to fire: faster and wilder the longer the wind-up.
- **Signature moves:** Cannon (harder shots), Sniper (tighter aim), Dangler
  (hard to check, no slowdown with the puck), Pest (checks harder and from
  further), Playmaker (crisper passes, easier to receive), Wall (hard to
  knock off the puck, blocks more).
- **Journey:** three stages of three games (the pond tournament, the town
  league, the arena playoffs). Three chances; signing after each win; grudges
  that bring beaten teams back sharper and rougher; a friend's crew in the
  final when you have added one. Saved between sessions. Points: goals,
  one-timer goals, the win, the margin, shutouts, the stage, the title.
- **Shootout:** three misses and out; the goalie leans toward the side you
  favour and sharpens as you score.
- **Daily pond:** the day's seed picks the rivals and one twist (wind,
  blizzard, glassy ice, tiny nets); its own board; on the launcher's desk.
- **Scores and trophies:** the Journey, Shootout and Daily boards go through
  the arcade's score files (and ghost-sync to the online boards); six
  trophies; runs for the launcher's stats.
- **Keys:** both keyboard halves rebind in Settings.
- **Online (layer 2):** rooms by six-letter code through the leaderboard's
  Supabase project; STUN to learn each machine's public address; UDP hole
  punching (HELLO / HELLO_ACK at every address, ten a second); the relay
  (the project's Realtime broadcast channel, named after the room's random
  key) when that fails; rollback with two ticks of input delay, up to twelve
  ticks of guessing, the last 32 states kept, fingerprints every 120 ticks;
  the host's setup acked by the guest. Head to head (the same skills on both
  sides) or both players on one team against the computer. The setup
  carries the host's Game speed (wire version 2, from 1.1); a packet from
  another version is recognised by its header and the player is told.
- **Rival crews (layer 3):** this machine's players' habits (shots, passes,
  checks, puck time, where they aim) add up over games into four numbers the
  computer plays a crew by. A crew travels as one strict line of text under
  an eight-letter code; friends' crews are kept on the machine (up to eight)
  and one is drawn for each new Journey's final.

## Single player (built 2026-10-22, v1.1.0)

The owner asked for more to do alone and picked all eight ideas offered:
skills drills, a Winter season, playing in goal, King of the pond, gear to
earn, a notice board, naming the crew, and kid stats with a scrapbook.

- **Skills drills** (MODE_DRILL, game.c): one player, a clock or a count, a
  score, a medal and a board each. Tin cans (cans on the pond net's frame;
  a shot that crosses the goal line under a standing can knocks it off),
  Boot slalom (five pairs of boots, puck on the stick, time plus two
  seconds a boot knocked over), Keep-away (points for every tick the puck
  is yours; three chasers that sharpen as the clock runs, and carry it away
  from you when they have it), One-timers (a computer friend feeds you in
  a lit circle at the town rink, past a goalie who wakes up as you score)
  and Faceoffs (ten drops against a centre who reacts quicker each time).
  Every drill is game state like the rest: deterministic, copied, hashed.
  The lesson card comes the first time, and a hint line during that go.
- **A player in goal** (setup.goalieBy, rinks only): Up/Down on the
  who's-playing screen. The skate keys move the goalie in a box in front
  of its net, Shoot held is the butterfly (more reach, less speed), Check
  is a poke check, and a puck it holds can be passed out (Pass) or frozen
  for the whistle (Shoot, or a wait). On the pond the player skates.
- **In goal**: the shootout with the sides turned round; the shooters are
  the town's kids with their signature moves, sharper the longer you last;
  three goals and you're out.
- **First to N** (setup.goalsToWin): no clock, no periods; King of the pond
  plays first to three on the pond.
- **Winter season** (season.c) and **King of the pond** (ladder.c) are
  bookkeeping around ordinary games, like the Journey: no raylib, seeded,
  saved, tested headlessly.
- **The locker room** (profile.c, gear.c): the crew's name and colours,
  each kid's name, number and gear, the goalie's name and number. Gear
  belongs to the crew's five places, so a kid signed in the Journey
  wears the gear of the kid they replaced. When the crew's colour is close
  to a rival's, the rival wears its away jersey (teams.c). Online games
  show the plain Rink Rats on both machines: the other computer can't see
  your locker room, and looks never touch the rules.
- **Records** (stats.c, board.c): every finished local game becomes a
  GameReport read from the final state alone; it adds to each kid's
  numbers, makes scrapbook firsts, and ticks off notice-board notes, whose
  gear is given and shown on a card of its own before the results.
- None of this goes over the network: the new setup fields are 0 in every
  online setup (wire.c doesn't carry them). (The pace and the rules fixes
  below do change online play: 1.1 and 1.0 don't play each other.)

## Pace, people and the rules fixes (2026-10-23)

The owner found the game too fast to follow and the people too blocky, and
asked for a full list of what's wrong. Five read-only audits (rules, render,
modes, menus and input, online) went through the game; every finding was
fixed, or is listed as left open below.

- **Game speed** (Settings, 50-100%, 70% to start): fewer ticks a second
  (dt x speed into the tick accumulator, and into the effects), nothing else
  different, so a slower game is the same game. Online both machines step
  at the host's speed, which travels in the setup.
- **People:** the canvas is drawn at twice the size (winscale's
  supersampled target, scaled down once), and the skaters and goalies are
  drawn again with round heads, faces, toques, outlines and a little more
  size.
- **Rules:** goalies give rebounds (they used to swallow every shot) and
  save each shot once; a blocked puck drops off the blocker; a stick pushed
  straight back turns the skater round; the computer takes the shortest way
  round a net (ai.c RoundBox, along its corners) instead of pinning itself
  on it, fetches a puck tight to the frame from its nearest side, and never
  carries the puck over its own goal line; nobody passes to a knocked-over
  teammate; a player's press made during a cooldown waits up to 40 ticks
  instead of vanishing (the computer's doesn't: it decides again every
  tick); Tin cans wants a shot (a carried puck under a can is a miss) and
  perfect aim always hits; an own-net goal in the shootout is a miss;
  one-timer counts are right; the snow comes to exactly 0.7 a period.
- **Online:** after the final whistle a machine stops stepping (only keeping
  level with the other's tick), so the result settles at any lag (before,
  above about 40 ms each way both machines waited forever); the results
  card keeps the connection going; a guest behind a strict router starts the
  relay anyway and the host also answers where the guest's HELLOs come
  from; a direct path that goes quiet for a second brings the relay in;
  the host gives up after 30 s, the relay's connect after 12 s; Cancel
  says goodbye; the poll limit is told; quitting can't hang on a dead DNS
  server; the other player's shots and hits that arrive late (on ticks
  stepped again after a correction) still get their effects and sounds,
  once (Session_OnLate).
- **Menus and records:** Alt+Enter is never Enter; a pad's B cancels a key
  wait; keys that clash in a hand-edited config.ini are put right on
  loading; the Controls card shows the keys as bound; a pad unplugged
  mid-game hands its skater to whoever is sitting out; In goal counts as a
  game for the crew's goalie; online trophies reach the news card; the
  Journey and Season hubs say how long their periods are.
- **Left open, by choice:** scores made at different Game speeds share the
  same boards (slower is easier); restarting a Journey or Season game from
  the pause menu isn't a loss; a goalie still smothers a teammate's soft
  pass (as in real hockey); with two keyboard players, Esc drops the one
  who joined last; save failures stay silent; the server's global caps
  answer like the per-connection limits (needs a server change).

## Five a side (2026-10-25)

Every team skates five (TEAM_SIZE 5). A roster runs quick, balanced, big,
quick, big (Game_RosterBuild), which is also where each kid lines up for a
faceoff: left wing, centre, left defence, right wing, right defence (rink.h's
FORM_ numbers). Everything outside the rules core was widened to match.

- **One active skater, four in support:** a team's computer plays one skater
  at the puck (the carrier, or the nearest to it); the other four hold a
  formation around the play (ai.c), so there is always someone to pass to
  and a lane to close.
- **No whistle:** the computer's goalie holds a puck he stops, and his team
  gets it back from his glove. He plays it out when a teammate presses Pass
  (to them) or Shoot (up the ice), or by himself after five seconds
  (GOALIE_HOLD_MAX), to the nearest teammate nobody is standing in front of.
- **Couch:** four players all fit on one crew, so nobody sits out, and the
  who's-playing screen's notice about a fourth player is gone.
- **Rosters:** every town team has five kids, the two new ones with signature
  moves that keep the team's feel (teams.c); the Rink Rats add Scoot (quick)
  and Boomer (big). The locker room has a tab for each of the five, the
  Journey signs from five, the season's lines and King of the pond's all-star
  crews run to five, and a shared crew carries five kids (schema.sql's
  pk_crew_ok allows it; not applied live yet). Old save files with three
  kids still load, with places 3 and 4 falling back to the defaults.
- **The pond keeps one home:** with no goalie, one support skater (the right
  defence by choice) stands in the mouth of the net whatever the rest are
  doing, as kids do on a pond. Without him the first version of five a side
  scored sixteen goals a side in four minutes, every one a long shot into an
  empty net.
- **The levels** (ai.c's kLevels, game.c's kGoalieSpeed/kGoalieReact):
  easy skates at 84% speed, waits half a second between decisions, shoots
  from 180 out, scatters its shots by 10 and has a slow goalie; normal 92%,
  a third of a second, 215, 5; hard full speed, a tenth, 240, 2, and a
  quick goalie. Hard's support skaters also step out further to a carrier
  (zone 110 against easy's 60) and their goalie plays a held puck out
  sooner. In a Quick game the setting is the other team's: a team with a
  player on it always gets normal teammates and goalie, as in the Journey,
  the season and King of the pond. Computer against computer over forty
  games a pairing (two periods of two minutes): easy loses to normal 5-35
  on the pond and 0-40 on the rink, normal loses to hard 9-31 and 4-36,
  like against like scores two to five goals a side, and no game ends in a
  whistle for a held puck. A scripted player (skates at the puck, shoots
  from in close, no one-timers) beats easy 24-6 on the pond and 30-0 on the
  rink and loses to normal and hard; the owner's playtest sets the final
  numbers.

## The menus (2026-10-26)

The owner asked for a menu "that fits the style of the game, not a crappy
animated menu" and picked "night at the pond" for every screen. So the menus
are a still picture of the pond as it is in play (render.c's
Render_MenuScene: the sky, the town, the string lights, the ice and the two
nets, with the backdrop's clock stopped so nothing twinkles, waves or
falls), and everything is painted on boards of planks (screens.c's Board):
titles hang on two ropes from the top of the screen, the main menu is one
tall sign planted in the snow at the left end of the pond with the sixteen
ways to play in four groups, and every other screen's panels are boards too.
The chosen line is marked with a puck. Behind the title and the main menu
the crew stands about on the ice in the locker room's colours and gear, the
goalie at his net (Screen_SetCrew tells screens.c whose crew); the other
screens use the empty pond, or the venue you are about to play as before.
Lines drawn straight on the ice or the snow get a dark edge (Lettering) so
they read anywhere. Up/Down walk the sign, Left/Right jump a group.

## What is verified, and what is not

- Headless tests (`make test`): the rules, the venues, goalies, slapshots,
  traits, twists, the shootout, the Journey and its save file, the packet
  format (including noise and damaged packets), rollback over a pretend
  network with lag, jitter, loss, duplicates and reordering (both machines
  end on the same game as one machine playing every press), crews, the
  STUN parser, a loopback socket, the server's JSON and the relay's messages.
- Two processes on one computer through the real online code (a stand-in
  for the room server): a direct game, and a relay game through the live
  Realtime channel with about 150 ms of lag; both ended with matching
  fingerprints, and the guest saw the host leave.
- The server's functions (schema.sql, version 3) on a local Postgres 16:
  every call, its refusals, its limits and the roles' access.
- Single player (1.1.0), headless: every drill from Ready to its medal,
  played by scripted players of three skills (their scores beside the
  medal table in game.c); a player in goal (the box, the butterfly, the
  poke, holding and playing it out, the whistle); In goal; first to N; the
  record counters; the season's schedule, simulated games (6,000 of them:
  scores, sudden death, home and form edges), table, scorers and playoffs;
  the ladder's challengers rung by rung; the locker room, gear, stats,
  scrapbook and notice board; every save file round trip and hundreds of
  damaged ones.
- 2026-10-23 fixes: each rules finding has a scripted reproduction that
  failed before and passes now (rebounds 400 of 400; own goals 68 to 4 in
  60 pond games; a lone chaser reaches a puck resting behind a net from
  every start, 2,496 of 2,496 (962 failed before), and a puck dumped there
  is touched in 1.3 s on average; the longest loose-puck spell is 2.5 s on
  the pond, 4.0 s at the rink). A second, independent check of every
  finding against the code found the rest. The four golden fingerprints
  were pinned again for the new rules; Keep-away's bronze dropped to 400
  ticks, since its chasers no longer stick on the nets. 695 checks in all,
  plain and under ASan/UBSan.
- Online, two copies of the real netui.c in one process over a pretend
  network, server and relay: games at 5 to 150 ms each way and through the
  relay at 40 to 120 ms all reach their results about 1.5 s after the
  whistle; 30 games with loss, jitter and duplicates end with no error and
  no desync; strict routers at either end or both connect; a friend on
  another version, a poll limit and a relay that never connects each give
  their own message. A test steps two sessions three ticks apart and checks
  that every event of the other player's is shown once (40% weren't).
- `make shots`: every screen and moment as a picture (158 in all).
- Not yet: a game between two real computers on different home networks;
  the room and crew calls against the live server (they wait for the
  version 3 schema to be applied there); how the computer plays a friend's
  crew, by eye; the drills' medal targets against real players (they're set
  from scripted players, a step easier where steering and timing count).
