# The Blackjack Club

**0.1.8 · Windows x64 · RDR2 1.0.1491.50 · Story Mode**

Download: [Nexus Mods](https://www.nexusmods.com/reddeadredemption2/mods/12627)

Play blackjack in Van Horn, Rhodes and Blackwater. The saloons raise the stakes at night. Sit down before the change and you keep your original buy-in and chip values until you leave.

## Table stakes

| Saloon | Day buy-in | Minimum | Night buy-in | Minimum |
| --- | ---: | ---: | ---: | ---: |
| Van Horn | $4 | $0.02 | $40 | $0.20 |
| Rhodes | $20 | $0.10 | $200 | $1 |
| Blackwater | $100 | $0.50 | $1,000 | $5 |

Day runs from 09:00 until 21:00 in game time. Check the buy-in prompt before sitting down. Your opening wager can reach one standard buy-in, limited by your current chips and rounded down to a whole minimum bet. Wins above a buy-in stay in your stack. Insurance, doubling, splitting, rebuys, payouts and challenges use the game's own rules.

## Skip a wait

Tap **Tab** on keyboard or **RB** on an Xbox controller when **Skip** appears. If you remapped **Blackjack Split**, use that binding. On your turn it still controls Split. Leave Skip alone to watch the game at its usual pace.

- After **Place Bet**, tap once to skip the deal and earlier seats. You get control back for insurance or your next decision. After confirming insurance, you can skip the remaining wait.
- Play out both hands after a split. **Skip** becomes available as your final turn closes. After **Double Down**, you get to see your last card first. Even if you bust, one tap takes you past the remaining players to the result.
- Once you see the result and the dealer starts moving chips, release the button, wait for **Skip** and tap again to skip payouts and collection. This also works when the dealer has blackjack. You choose the next wager yourself.

Each tap requests one destination. The screen fades out and back in over one second each way, like Poker. The time under black depends on the table. If your turn comes up during the fade, the picture starts returning right away. If a new player takes too long to settle in, the picture returns and you can tap again once the deal starts. The game handles seating and departures. The mod never changes playback speed or selects a move for you.

## Other players

Players already seated start with the game's random spread of roughly two thirds to four thirds of a buy-in. Replacements bring a standard buy-in. Betting styles affect opening wagers only. Some players press after a win or chase a loss. The game controls their cards, decisions, departures and replacements.

Each gambler's cash follows their last settled stack. Native robbery, honor, witnesses and bounty consequences still apply. Stock loot bonuses may apply. The mod reconciles large sums only for a verified final cash event. If another mod replaces that event, the game's item limit may apply. Unloaded actors are forgotten.

## Portraits

The mod checks the four saloon seats when you join, when someone takes an empty seat and when you return to the table. It can restore a late photo to the game's own player list. The camera can move on to the other seats while one completed photo loads. A face may take a moment to appear.

The Blackjack Club can run alone. With Bounties Expansion loaded, it separates the first player's verified photo from the bounty poster's local cache entry. With The Poker Club 0.12.1 installed, The Blackjack Club handles portraits while you are seated at a saloon blackjack table. When you leave, The Poker Club gets the camera back. Both mods can stay enabled.

## Installation and settings

Close the game. Use Alexander Blade's ScriptHookRDR2 and one compatible ASI loader. Install the following files with their folders beside RDR2.exe.

```text
TheBlackjackClub.asi
TheBlackjackClub/config/TheBlackjackClub.ini
TheBlackjackClub/docs/README.md
```

The mod runs offline. Keep it out of Red Dead Online. No other Club mod is required. Avoid running two blackjack speed or stake mods at the same time.

Edit the INI with the game closed. Each town has DayBuyIn and NightBuyIn in whole dollars. Supported values are multiples of $4 from $4 through $5,000. Each buy-in buys 400 chips. Two chips make a minimum bet, so a 3:2 natural pays exactly to the cent. Invalid values fall back independently.

| Setting | Default | Use |
| --- | ---: | --- |
| Enabled | 1 | Set to 0 to keep the mod inactive. |
| NPCWagers | 1 | Set to 0 to keep the game's original wager sizes. |
| NPCCash | 1 | Set to 0 to leave NPC cash entirely to the game. |
| Skip | 1 | Set to 0 to remove the extra Skip prompt. |
| RepairCardPortraits | 1 | Set to 0 to stop this mod's portrait repairs. Existing 0.1.0 settings use 1 when the key is absent. |
| HandHistoryHands | 10 | Keep 0–10,000 settled rounds. Zero stops new entries. |
| Diagnostics | 0 | Set to 1 for detailed skip events and frame-rate samples. Basic session logs and hand history are independent of this setting. |

The local log folder is `TheBlackjackClub/logs`. The session log is `TheBlackjackClub.log`. The rolling journal is `TheBlackjackClub.hands.log`. Monetary values in the journal are cents. A signed net includes all hands and insurance.

For an update, replace the ASI and guide and keep your own INI and logs. Missing or invalid keys use the defaults above. If you want the new defaults with an older INI, set `HandHistoryHands=10` and `Diagnostics=0` in `[General]`.

To disable the mod, close the game and move the ASI out of the game folder. **Keep a separate save before installing.** Money won, lost or taken, honor changes and bounties may persist in your save after removal.
