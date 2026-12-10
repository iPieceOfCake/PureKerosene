# How to crack a game feature (lessons from Cash & Bank, 2026-12-09)

1. **Learn from a working example.** Build a game-side trace (moneytrace.cpp is the template). Have the user do the real
   thing, in the game or with another mod such as Menyoo, and copy what the game received: class, definition, parameters,
   amount format. Guessing cost hours; one traced example solved each part in minutes.
2. **Trace where everything passes.** 00DAAC10 (transaction submit) sees every transaction; B7C840 (wallet commit)
   doesn't see removals.
3. **Trace safely.** Inline detours with a prepared trampoline, off by default, SEH around reads. Hardware breakpoints
   crashed the game.
4. **Read values as the game stores them.** The payment amount is a float; negative amounts are clamped to +$1.

The trace tool from Cash & Bank is kept in src/moneytrace.cpp (out of the menu): research/cash/NOTICE.md says how to switch it back on.
