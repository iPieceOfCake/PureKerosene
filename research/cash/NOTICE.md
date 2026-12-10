# Cash notice (instant HUD counter, pickup sound, "received" notice) - state 2026-12-09, game 1.0.2.1

## SOLVED for BuckMe (2026-12-09 20:07, tested in game): src/cashpay.cpp
Every pickup / payment / purchase is a transaction object processed by the game's per-frame flush (call chain
2EDB7B0 -> 2EDC50B -> BFD4C5 .. BFE0B1 -> 1A27ECB dispatcher -> per-class handler -> B7C840 commit). Editing item
quantities directly never makes one, which is why the HUD and notices stayed quiet.
- 02EDE700() -> the player's inventory manager.
- 01BDFA40(manager, u32* handle, params*, u8* flags): create + submit a BuckMe payment (object class 06394160).
- Params class 0670ED20 (0x40 bytes), identical in every real payment: +08 u64 74B31BE3_00000000, +10 definition
  644AFCBE, +14 u8 1, +18 652BB85A, +1C 0, +20/+24/+28 list of 12-byte {u32 64C35A35, FLOAT amount, u32 0},
  +30/+34/+38 empty u32 list. The amount is a float (an int there gave $1); exact up to 2^24, so split larger amounts.
- Result: money arrives with the notice, instant HUD, and an "Unknown" entry in the BuckMe app (same as Menyoo).
- Cash pickup transactions: 02ED5D60 (class 06394230, params 0655D180, definition 694CF143); the amount comes from the
  pickup entity, so not usable without one.
- Pocket cash (SOLVED 20:17, tested: cash sound, counter, instant): the same submit 01BDFA40 / params 0670ED20 with
  definition BC9403C8, +08 0, +14 0, +18 E9458527, entry {64C35A35, float amount, 0}. Taken from 0333C930, the game's
  "give this ped cash" (peds without an inventory get the old 16-bit money field at [info+0x54] instead).
  Changing the entry hash does not pick the account (7C407083 there gave $1 to BuckMe): the definition does.


Goal: after Kerosene's Add on Pocket Cash / BuckMe Checking, the game shows what Menyoo shows: the cash sound, the counter
updating on the spot, and for BuckMe the "unknown person sent you money" notice.

## What the game does (RVAs, image b99f876b74d4a77f, all read off the code, none guessed)
- 00B7C840 `commit(record*)`: end of every wallet change. Calls the four getters (bank B7C910, stash B7C990, cash B7C9E0,
  total B7CA30), posts the HUD message B7CA60(total, cash, stash, bank), then looks at the record:
  - [rec+8] < 0 -> 03325F20(rec) (spent path);
  - [rec+8] > 0 -> 00B7CCA0(rec) (received path, see below);
  - [rec+8] == 0 and [rec+0x18] > 0 -> 03326090(type, 0, [rec+0x18], id, flag, mask) directly.
- record layout: +0 u32 source tag (0 = ask the object), +8 i64 amount (a real $11 pickup logged "+8 = 11, +0x18 = 0"),
  +0x10 i64, +0x18 i64, +0x20 u8, +0x28 object*, +0x30/+0x34 list capacity/count, +0x38 list*.
- [rec+0x28] is a short-lived object (vtable +0x68 -> descriptor with +0xC/+0x10 hashes, +0x90 = IsA(hash), fields
  +0x50 owner, +0x114/+0x118 ids, +0x168/+0x16C). A pointer saved from one change was not valid later (vtable differed).
- 00B7CCA0 (received): looks up things with 03314E90 and 03326250, may post 033262B0(...), then 03326090(type, [rec+8], [rec+0x18],
  [obj+0x118], isA97039A97, mask), then 05A820C0([obj+0x50]), and if [rec+0x10] > 0 posts 033262B0(0x3EB4E114, ...).
- 03326090 -> 033260F0: builds an event in a global pool (qword at 0x5242972 past 033260FF) via 03326210 and queues it (01158AD0).
- Callers of the commit function: 01DDFBD8 and 033253C6.. (inventory-node listeners in a dispatch table at 1A28010 keyed by
  node type hashes, state field [node+0xEC] == 5).
- Values seen on real changes: type 694CF143, id 00000000, flag 1, mask 0x46006E..0x460090 (varies).

## What was tried (all in src/cashnotice.cpp, off by default)
1. Hardware-breakpoint trace (debug registers): crashed the game. Removed.
2. Read-only probe of the player entity as the object: wrong object (its vtable +0x68 faulted).
3. Inline detour on 00B7C840 (13 stolen bytes, trampoline). Works: it sees every wallet change and learns type/id/flag/mask.
4. Replay of 03326090(type, amount, 0, id, flag, mask) after Add: runs without a fault, but no sound and no counter change.
   So the cash event alone is not enough; a real pickup does more (B7CCA0's other calls, or a transaction/inventory-change
   list that the HUD listens to).

## Ideas not yet tried
- Call 00B7C840 / 00B7CCA0 with the real object from inside the detour (e.g. queue a fake record and run it on the next
  real change, or hook earlier, where the transaction object is created).
- Find the code that creates the transaction object and the inventory change list (entries of 0xD8 bytes, new qty at +0x20,
  old at +0x88, item def at +0x60) and call that with our delta instead of editing the quantity directly.
- Spawn a real cash pickup next to the player (CREATE_PICKUP 0xC22A05A7045F73AF; type hash and value unknown).
- Which natives Menyoo-like tools call (research/cash/NOTES.md lists the transaction natives 6798EC4C..., EA985A67..., etc.).

## Removing money (SOLVED 20:47, tested in game: red minus with the right icon, sound, instant HUD, Zero Out works)
- Removals are their own transaction: 0114A4C0(manager, u32* handle, const u8 id[16], i64 qty, u32 definition 8F86DE4F)
  = "remove qty from this item stack". It builds class 06393C80 (params 066E4B30: +10 definition, +18 the 16-byte id,
  +28 qty, +30 the item type 7C407083) and submits it through 00DAAC10. The id is the item record's +0x20 (02EC0C50 passes
  it that way); the quantity is the record's +0x18. Kerosene plans which stacks lose how much (wallet::planSet) and
  removes from each.
- These never reach the wallet commit B7C840 (the first trace saw no removal at all); the trace on 00DAAC10 did.
- The "money spent" message 033265B0(amount) alone shows nothing (tested).

## Earlier dead ends
- A negative amount in these payments is clamped: -1000 gave +$1 to both pocket cash and BuckMe (20:22). So payments only add.
- BC9403C8 is the generic "give items to a ped" definition: 0333E6F0 fills +18 (item kind; E9458527 = cash) and the entry
  hash from data. Its neighbours 0333BDE0 / 0333CAE0 / 0333D960 also only give.
- Taking money goes through purchase-style transactions (change logged "bank -3", definition 05A6C39D, handler 03325690,
  class IsA 0C35DA6E), which carry the item being bought. Not reproduced; Remove / Set lower / Zero Out stay direct edits.

## The money trace (kept, not in the menu since 2026-12-09)
src/moneytrace.cpp is still built in: it hooks the wallet commit (00B7C840) and the transaction submit (00DAAC10) and logs
every money transaction (class, parameters, lists, call path, the module that started it). Its menu toggle was removed
from Player > Cash & Bank. To use it again, put this row back in cashbank.cpp's build():
    m.toggle("Trace Money Transactions (Diagnostic)", &moneytrace::g_enabled,
             "Writes every money change the game makes ... to ViceHook.log.", [] { moneytrace::set(moneytrace::g_enabled); });
(or call moneytrace::set(true) from code). Then do the real action in game or with another mod and read the
"money trace" lines in ViceHook.log.
