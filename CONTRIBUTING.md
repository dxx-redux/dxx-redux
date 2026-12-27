Contributing to DXX-Redux
=========================

Thanks for helping out. A few people review everything in their spare time, so the easier a pull request is to
check, the sooner it gets in.

Before you start
----------------

- **Bug fixes** can go straight to a pull request.

- **New features, new options and gameplay changes:** open an
  [issue](https://github.com/dxx-redux/dxx-redux/issues) or ask on the
  [r/Descent](https://discord.gg/Wx3jpRH) or [Descent Developer](https://discord.gg/GNy5CUQ) Discord servers first.
  Anything that affects difficulty or multiplayer balance needs agreement before it's worth writing.

- **New libraries:** ask first. Redux must build and run on Windows, Linux and Mac.

- **Multiplayer exploits:** If you have a bug that allows multiplayer cheating or denial-of-service attacks
  (crashing other players' games), don't post the details publicly. Send a maintainer a private message on Discord
  so it can be fixed first.
  <p><small>(Note: This rule is looser for cheating. Redux, like most versions of Descent, uses a protocol
  that puts a lot of trust in each client; this makes cheating very easy for any sufficiently-determined player,
  but our community prefers how the game feels this way, so we have no plans to change it.)</small></p>

Coding guidelines
-----------------

- **One topic per pull request.** Leave out unrelated cleanup, reformatting and renames. If you have several pull
  requests open that touch the same code or depend on each other, say so and say which should go in first.

- **D1 and D2.** Most of the code has two copies, in `d1` and `d2`. Update both copies unless the change only
  applies to one.

- **Match the code around it.** Redux is written in C, using tabs for indentation (ideally; it's not consistent
  yet). Add comments where the purpose of code isn't obvious, or where a contract between caller and callee needs
  to be explicit, e.g. expected buffer sizes for parameters.

- **Code from third parties:** say where it's from, in the code and in the pull request. Third-party code must
  be available under a license that allows using it here. What you contribute is under the license in
  [COPYING.txt](COPYING.txt).

- **Code written by AI agents** is allowed, but must meet the same standards as code written by humans. See 
  "Pull request guidelines" below.

- **Leave `ChangeLog.txt` and the version number alone.** We update those when we issue a new release, not on
  each pull request.

Multiplayer, savegames and demos
--------------------------------

- **Network protocol changes:** if players with and without your change can't play together, `MULTI_PROTO_VERSION`
  in `d1/main/multi.h` and `d2/main/multi.h` needs to be incremented so that a clear error message is displayed
  if they try to. One increment per release is enough; if it's already higher than in the last release, leave it.

- **Packets sometimes get lost.** Any packet that must be transmitted for the game to work correctly will need
  resend logic.

- **Don't trust what other players send.** Check player numbers, object numbers, lengths and so on before using
  them.

- **Old savegames, demos and player files** should still load in new builds of Redux. If your change modifies
  what's written to those files, call that out.

Testing
-------

- Build both games. The [README](README.md) has the steps for Visual Studio, msys2 and Linux. Pull requests aren't
  built automatically, so a build that breaks is only noticed if someone tries it.

- Play it. Use a debug build (`-DCMAKE_BUILD_TYPE=Debug`) at least once to ensure the game's `Assert` checks are
  passing.

- Test multiplayer changes with at least two players, and with an observer if they could be affected.

Pull request guidelines
-----------------------

- Say what changes for the player and why, how you tested it, and what you couldn't test. Add a screenshot if a
  menu or the HUD looks different.

- Commit messages start with a short line that says what the commit does, like
  `Fix D1 .hx1 robot replacement support`.

- You're responsible for what you send, whatever tools you wrote it with. You should be able to explain your work.

- Some review comments may come from an automated tool. Fix what they point out, or say why it doesn't apply.
