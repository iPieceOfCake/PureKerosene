# Cash notice (instant HUD counter, pickup sound, "received" notice) - state 2026-12-09, game 1.0.2.1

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
