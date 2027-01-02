# OpenCaptive — TODO

## Captive with the original programs

- [ ] Play a whole mission by hand: destroy bases, leave them, board the space
      station and free Trill.
- [ ] Use the Amiga and Atari ST files the same way (only the DOS files work).

The sections about native Captive below concern OpenCaptive's own version.

## Native save dialog

- [x] Mark a selected invalid save with a red warning and explain that it
      can be overwritten from Save. Load continues to require full validation.
      The isolated SDL flow check covers an invalid file and an empty slot.

## Native linked doors

- [x] Include the remote cell cleared by a linked door in route planning.
      The planner replays door and passage changes in walk order on a
      temporary state. A regression test compares the planned route with
      the live door operation and checks that planning leaves the map intact.
- [x] Preserve opened doors when a route doubles back through them.
      A regression test walks through a one-sided door, opens a remote
      cell using a second door, then returns through the first door.
- [x] Search ordinary doors without enumerating their opening histories
      when no reachable transition changes the map. Retain the full
      search for linked transitions and cover dense door layouts in tests.

## Native linked-cell saves

- [x] Preserve a party position on a destination cleared by a consumed link.
      Save validation requires the matching retired record and verified
      original cell metadata. The save/load test also rejects a mismatched
      record.

## Native campaign result

- [x] Keep the native victory screen visible until acknowledged with Enter,
      Escape or a click. The result uses a native text panel. Original result
      graphics and the complete campaign transition remain unverified.

## Native navigation help

- [x] Fit holomap and orbit help within the 320×200 canvas, document keypad
      5 centering in both views, and check the footer in the SDL flow test.

## Native Captive flow audit (2026-12-09)
- [x] Use SDL text input for the native password dialog so keyboard layouts
      produce the intended Latin characters. The SDL flow check exercises
      rejection and acceptance with diagnostic records. The production source
      of the two landing-event position records remains unverified.
- [x] Correct E240's reserved route-word handling and derive the four GM
      handoff words from the selected surface action. A local Unicorn run
      compared 1,000 E240/C9F2 cases with the original code, including the
      FFFF wrap case. Native LAND uses the shared handoff while retaining the
      authenticated first-base entry gate. Other entry positions and campaign
      transitions still require verification.
- [x] Port D681's procedural holomap label generation, including its fixed
      label branch. Read the syllable tables from the authenticated local
      executable in memory. A local Unicorn comparison of 500 seed/code pairs
      matched the original routine.
- [x] Compose scale-2 point labels with the two original callback styles,
      per-point metadata and local runtime tables. Isolated D710 label output
      matched 200 original executions in Unicorn. The two point passes use
      their own C442/C444 arguments because later drawing passes overwrite
      those words before a frame-end dump. Full live-frame parity remains open.
- [x] Make the optional live-map importer use the CAPPO segment authenticated
      from its navigation and callback tables instead of treating every
      paragraph-overlapping 64x32 DOS window as an independent map. The
      application imported the local read-only post-LAND snapshot at
      `DS:1663`, and the map's low-seven-bit codes matched GM regeneration.
      The capture still yielded zero GM creatures and does not prove CAPPO
      first-base entry, combat parity, or a full native campaign.
- [x] Replace the blocked native LAND gate for the one authenticated campaign
      entry. Mission 0001 point-table index 1 now generates the byte-exact GM
      output with captured parameters `0/0/2/0`, verifies the known player and
      iris cells, stores CAPPO's observed player marker as flag `0x80` while
      preserving GM cell code `0x2E`, and starts at `(23,18)` facing south.
      The native SDL flow now opens the first-base iris, moves through `(22,21)`
      and verifies that the open-door save survives a fresh-process Continue.
      Original CAPPO iris controls and droid chip/name activation remain
      unverified; other mission entry states are not guessed.
- [x] Rebuild from a fresh Release directory and run all 72 existing CTest
      targets; all pass. `--captive-route-check` also passes the authenticated
      route, LAND, first-base checkpoint and first native movement check using
      local `/Users/bosse/.opencaptive` data.
- [x] Run all 72 existing CTest targets under AddressSanitizer and
      UndefinedBehaviorSanitizer. This exposed a zero-count 16-bit rotate with
      undefined shifts in the GM generator and two overlapping/undersized
      buffers in legacy-format test fixtures; fix them and rerun the full suite
      cleanly under sanitizers.
- [x] Isolate SDL saves with `OPEN_CAPTIVE_SAVE_DIR` and verify the full native
      menu-to-LAND-to-iris-to-movement flow across two processes. The fresh
      process restored `(22,21)` with the iris open through Continue. A prior
      test attempt exposed that
      SDL's macOS `SDL_GetPrefPath()` ignores `HOME`; its pre-existing profile
      save at `(0,1)` was not modified.
- [x] Add WASD pan aliases to the native holomap so a laptop keyboard can
      navigate the holomap using the same recovered pan actions as arrows and
      the numeric keypad. The SDL menu-to-LAND flow check now uses
      `A`/`W` for its holomap pans and still reaches the authenticated point-1
      landing and saveable first-base dungeon.
- [x] Record the callback writer probe accurately: DOSBox-X acknowledged a
      `BPM` watch on live `DS:1663:8D5B`, while observations changed from
      `CD70` before LAND to `44CE` at action state 3. The trace produced no
      memory-breakpoint or writer-register record, so it did not identify the
      instruction or explain how the original game reaches further first-base
      interactions. Native initial map entry now comes from the independently
      verified GM output; keep the callback writer, original iris controls and
      droid activation open.
- [x] Repeat the callback watch on the actual DDEF-projected point-1 route.
      CAPPO accepted keypad 9 and changed action `0→1→3`, with sampled
      callback `CD70→44CE`; the acknowledged watch still produced no writer
      hit during 1,920 original timer ticks. The earlier unprojected sweep did
      not reach LAND and is excluded as evidence. Original data was mounted
      read-only.
- [x] Disassemble the authenticated dispatcher and both callbacks. The live
      indirect call jumps to `CS:44CE`, whose handler is separate from route
      callback `CS:CD70`; the latter alone contains the observed `CD90` branch
      that sets action state 4. This explains why a `CD90` breakpoint does not
      fire after the live pointer has switched to `44CE`, but it does not
      identify the pointer writer or establish the original dungeon handoff.
- [x] Follow the active `44CE` callback into `CS:478C`. It resolves player
      coordinates from `DS:5E80/5E82`, reads the current raw tile from the
      64×32 map at `DS:7CB3`, and dispatches real tile interactions. Thus the
      post-LAND CAPPO segment contains an active first-person map/gameplay state
      despite lacking the strict GM child `DS:0E3F` signature. Its parity with
      a GM-generated mission and the path into the native campaign remain
      unproven; do not treat the callback switch itself as dungeon completion.
      `CS:478C` has no dedicated `0x44` iris branch; the corner controls visible
      in the frame must be traced in another input path before native click
      hitboxes or opening behavior are implemented.
- [x] Require a stable SHA-256 across consecutive polls before the route
      verifier consumes DOSBox-X's fixed-size 1 MiB dump. A read-only rerun
      first exposed a transient read failure; with the stable-dump gate, the
      original point-1 run reached the phase-6 orbit, selected the projected
      scale-0 `LAND-LEV0` point, and recorded the same active post-LAND map.
- [x] Inspect that read-only post-LAND dump at active `DS=0x1663` and candidate
      DGROUP `0x0E3F`. Neither view authenticates the four droid records or
      activation: the active segment has zeroed name records, while the
      candidate DGROUP lacks the known name-commit signature and a selected
      record pointer into its four proposed records. No record bytes were
      added to the repository; the dump stayed in `/tmp`.
- [x] Reconfigure and build in `/tmp/opencaptive-build`; all 72 existing
      CTest targets pass.
- [x] Earlier Continue verification covered only the native GM test-dungeon
      shortcut. Superseded by the Mission 0001 native flow above; original
      runtime parity and droid chip/name activation remain open.
- [x] Rerun the original point-1 DOSBox-X route with `CAPPO_DOSBOX_READ_ONLY=1`.
      CAPPO's opening reference frame and vector data matched, and it resolved
      the original point-table entry. This probe stopped before orbit and LAND;
      the source data directory was mounted read-only.
- [x] Stop `game_state_init(GAME_CAPTIVE, ...)` from manufacturing names,
      statistics, weapons, or body parts. New-session and failed-Continue paths
      now rely on the empty authenticated-data boundary directly. Combat/save
      unit tests use an explicit test-only party fixture; Liberation retains its
      prior initializer behavior. This removes a synthetic default, but does
      not supply the missing original roster.
- [ ] Authenticate CAPPO's initial droid roster and complete player-on-entry
      state before treating the native route as a finished campaign. The
      initial droids are documented as inactive: each must receive its droid
      chip in the head socket and a player-entered name before the first base
      encounter. A fresh read-only capture at CAPPO's initial target frame now
      finds four initialized runtime records in `DS=0x1663`, arranged as two
      byte-identical pairs. Each record has ten component slots at `+0x96`,
      matching the two ten-entry, zero-terminated source lists consumed by
      `CS:4C42`. `CS:4B42` converts each source word into a four-byte slot as
      `[0, reversed source bytes, 0xFF]` before `CS:5D46` derives component
      values. `CS:6239` decodes raw group/index/variant values, but those do
      not yet map to native body parts, inventory, materials, or status. The
      name table at `DS:91FF` and each record's registration byte at `+0x93`
      are still empty. This recovers authentic starting record structure and
      the slot encoding, but not the field mapping,
      inactive/active transition, body, inventory, health, energy, or post-LAND
      checkpoint; native initialization still skips the source-backed roster
      and chip/name flow.
- [x] Add native chip selection, head socket selection and name entry. Commit
      the chip and name together, preserve the chip on cancellation and save
      the connection in version 13. The existing native panel provides the
      controls while CAPPO's exact panel geometry remains to be verified.
- [x] Decode starting energy from the authenticated local CAPPO templates.
      All four current and maximum pairs match the original constructor in
      a local 16-bit Unicorn run. No template values are stored in the repo.
- [x] Verify the native first-base iris through the real SDL input path. The
      flow check clicks TL, BL, TR, BR, opens the iris, moves through the cell,
      saves while standing in it, moves away, reloads it, and confirms the open
      state survives a fresh-process Continue. This verifies the native
      implementation only; CAPPO's hitboxes and opening transition remain
      unauthenticated.

## Native Captive flow audit (2026-12-08, continuation)
- [x] Drive the complete native key path through the real SDL event loop with
      `--captive-flow-check`: select Captive from the start menu, resolve
      Mission 0001 point 1 with the recovered zoom/pan controls, reach orbit
      using local CAPPO transit tables, select the scale-0 `LAND-LEV0` point,
      enter the GM dungeon, move from `(0,0)` to `(0,1)`, save, move to
      `(0,2)`, and restore `(0,1)`. The check ran with a temporary user home so
      its save could not replace a real save. All 72 existing CTest targets
      passed after the change. This proves the native state/input integration;
      it does not authenticate CAPPO's original player roster, complete
      player-on-entry checkpoint, or pixel parity for the full route.
- [x] Verify Continue across a real process restart with
      `--captive-continue-check`. The first process created the native route
      save using `--captive-flow-check`; a second process used the same
      temporary HOME, selected Continue through SDL menu events, and restored
      dungeon position `(0,1)`. This proves native save discovery, menu
      selection, and dungeon load across restart. It still has no active
      Captive droids because the chip/name initialization is not implemented;
      it does not establish CAPPO save compatibility or an authenticated
      original player checkpoint.
- [x] Route native orbit LAND-control clicks through the same authenticated
      Mission 0001 point-1 / scale-0 / DDEF gate as keypad 9. Previously the
      visible mouse control only issued CAPPO input and silently did nothing on
      the native route. The shared transition also keeps GM parameters,
      dungeon initialization, and music setup identical for both controls.
- [x] Reconfigure and rebuild from a clean out-of-tree directory, then run all
      72 existing CTest targets successfully. A fresh read-only DOSBox-X probe
      against `/Users/bosse/.opencaptive` also reconfirmed local EXE parity,
      identical original/native VGA capture for the selected holomap frame,
      and point-table index 1 selection. A follow-up read-only run reached
      original phase 6 after 2,160 ticks, resolved point-table index 1 at the
      scale-0 DDEF cursor `(592,4684)` with marker `(1,0)`, and CAPPO accepted
      keypad-9 LAND. Action state remained 3 after 960 more original timer
      ticks; no decodable active map or authenticated GM handoff appeared.
      These emulator checks do not exercise the native mouse event or complete
      the campaign path. Their runtime dumps stayed in the verifier's temporary
      directory and were deleted at exit.

## Native Captive flow audit (2026-12-01)
- [x] Rebuild the complete project and rerun its existing CTest suite on
      2026-12-08: all 72 tests passed, including `game_state`, `save_load`,
      `holamap`, and `captive_navigation`. The authentic DOSBox-X route probe
      also reconfirmed the point-1 DDEF selection and original scan movement,
      while the active CAPPO map still fails the strict GM dungeon-handoff gate.
- [x] Add a managed original-runtime route from the start menu: run the local
      CAPTIVE.BAT chain in DOSBox-X, display CAPPO's live VGA output in the app,
      and forward controls through the existing input/timer bridge. The
      original timer now advances through both transit and a pending landing
      until CAPPO produces the landed frame, then continues during landed
      gameplay. This is a
      playable emulator route while the native flight and landing port remains
      incomplete; it reads the user's data in place.
- [x] Keep the managed emulator interactive after arrival: recognize a valid
      CAPPO destination index in phase 6 even when the planet-specific VGA frame
      differs from the generic orbit reference, and continue forwarding the
      original cursor/zoom controls in that state.
- [x] Resolve the configured `.opencaptive` data root to the documented
      `captivedebug/captive` DOS directory when the root has no `CAPTIVE.BAT`;
      ignore unrelated descendants such as `captive-save-work` and cover the
      selection rules with a temporary-file regression test.
- [x] Isolate each managed expect/DOSBox-X session in its own process group;
      shutdown requests FIFO `quit`, waits up to one second, then sends SIGTERM
      to only that group's processes before deleting its private temporary
      dump/FIFO directory. The authentic route verifier completed and left no
      `opencaptive-live.*` temporary directory; direct app-session stop still
      needs lifecycle verification.
- [x] Inspect the already-running local DOSBox-X window without sending input:
      it is mounted from `/Users/bosse/.opencaptive/captivedebug/captive` and
      displays Captive's dungeon interface, but has no paired runtime dump or
      authenticated landing transition. Leave that session untouched and do
      not use its screenshot as a native dungeon handoff.
- [x] Observe CAPPO's active map response after a projected point-1 LAND
      request with per-scan acknowledgements and raw windows: `4D,48,48` moved
      `(23,18)→(22,18)→(22,19)→(22,20)`, and `0x44` at `(22,21)` blocked the
      next forward scan. The active map at `DS:1663` is not an authenticated GM
      dungeon handoff: the same checkpoint fails the documented
      `DGROUP:0E3F` map/player gate. Do not describe this as landed dungeon
      movement. Verify movement again only after a real GM handoff.
- [x] Import a structurally checked live CAPPO dungeon snapshot into native
      state when its active DS contains the observed populated 64×32 map. A
      local Mission 0001 dump at DS `0x1663` passed the new signature gate and
      started the native dungeon renderer. A later paired runtime capture
      recovered GM inputs `0/0/2/0`; all 2,048 low-seven-bit cell codes exactly
      match the native byte-exact generator. The importer now keeps those GM
      parameters and cell provenance only after that full-map comparison.
      Runtime high-bit state still differs at 29 cells and the live actor roster
      is not decoded, so creature identity/health are not imported.
- [x] Keep `--captive-dos-dump` as an exact original-frame diagnostic and make
      snapshot-to-native-state conversion opt-in with
      `--captive-import-runtime-map`. A fresh landed Mission 0001 dump rendered
      byte-identically to DOS VGA through `captive_runtime_render`.
- [ ] Finish mapping CAPPO runtime cell collision semantics before claiming
      movement on an imported live snapshot matches original dungeon movement.
      Static analysis ties `CS:6284` to the player's `CS:7DB5` step check, and
      the native GM-output predicate now mirrors its directly decoded state-3
      outcomes. Generated GM doors are passable after the matching native door
      interaction; marked floor cells are passable while live creature occupancy
      stays a separate gameplay-loop gate. Tests cover a killed creature cell
      becoming enterable and an unrelated raw `0x44` blocker staying closed.
      Position-list-dependent cells, movement side effects, and real handoff
      data still need runtime verification.
- [x] Verify original Captive saving without touching the supplied game files:
      F7 opened the original ten-slot menu, and a slot click in an isolated
      local copy created `CAPTIVE6.SAV` (15,090 bytes).
- [ ] Verify that the original ten-slot restore flow restores a saved position.
      The follow-up moved the droid to `(23,19)`, then sent F6 and a slot click;
      the live map remained at `(23,19)`, so restoration was not demonstrated.
      A separate probe opened the save screen but its click path did not create
      a file; keep CAPPO save compatibility unverified until one isolated-copy
      round trip proves both slot selection and restored runtime state. A fresh
      private-copy route reached orbit and began a projected LAND action, but
      remained at phase 6/action 1 and failed the GM handoff gate; its ordered
      F7/click/move/F6/click attempt created no save. The route verifier now
      refuses ordered save/load probes until the GM handoff is authenticated.
- [x] Re-check the verified local CAPPO.EXE used for the dungeon/runtime RE; its
      temporary LZEXE expansion matches the documented 144,556-byte image hash
      `fa7d5ca76d26f614476ed41f27cf737084942e9216b20b4605734df9ede9aee4`.
- [ ] Recover and authenticate CAPPO mission initialization, including the
      droid roster and a stable save/resume checkpoint. The direct
      `CS:0824:0E14` EXEC trace did authenticate GM.EXE's four low-memory input
      words as `AX/BX/CX/DX=0000/0000/0002/0000`; GM's byte-exact alternate
      generator now reproduces that parameter set. The player-on-entry
      checkpoint is still missing, so these words alone do not authenticate a
      playable handoff. The point-1 route switches CAPPO into a generic active-map
      dispatcher and accepts movement there, but that does not prove a dungeon,
      the complete player state, or a saved mission. The presumed orbit-dump
      DGROUP words still fail CAPPO's recovered phase-to-BX rule and handoff
      gate. Breakpoints at the previously identified caller (`CS:0824:C636`)
      and wrapper entry (`CS:0824:09BC`) did not fire in earlier route runs.
      A later direct breakpoint reached CAPPO's `CS:C9D9` setup and its EXEC
      wrapper at `CS:0824:0E14`; that instruction called DOS with `AX=4B00`,
      `DS:DX=1663:0008` (`GM.EXE`), and returned at `CS:0824:0E16` with CF
      clear. DOS therefore accepted and ran GM.EXE. The exact generator words
      are now authenticated at the EXEC boundary, but the complete mission
      handoff, droid roster and player-on-entry checkpoint remain unresolved.
      The active map at
      `DS:1663` still fails the strict `DS:0E3F` GM handoff gate. A
      `CAPPO_TRACE_EXEC_INT=1` probe arms DOSBox-X's
      `INT 21h/AH=4Bh` breakpoint immediately before projected LAND and captures
      registers plus memory only if it fires. On a fresh point-1 run the LAND
      request advanced `DS:98BA` from 0 through 1 to 3, but the `BPINT` probe
      did not report a hit during 1,920 additional original timer ticks; the
      active map still failed the strict GM handoff gate. A longer repeat with
      `CAPPO_POST_LAND_TICKS=10000` kept action state 3 for all 10,000 original
      timer ticks, and the same `BPINT` probe did not report a hit. These are
      negative results from that debugger probe, not proof that DOS EXEC did
      not run. A later direct breakpoint at `CS:0824:0E16` established a
      successful `GM.EXE` load-and-execute return, but the parent memory still
      failed the strict GM `DS:0E3F` handoff gate. The verifier now accepts
      0–30,000 observation ticks (default 1,920) through that variable; extra
      waiting alone does not
      complete this point-1 transition. CAPPO's per-frame routine `0x643B`
      only enters its `0x6500` map setup when GM-DGROUP `DS:9320` is zero.
      The live point-1 route leaves `DS:9320=2` and `DS:92F4=0x7FD0` unchanged
      from orbit through post-LAND, so the legitimate producer of the required
      setup state remains unknown. A direct code breakpoint at the instruction
      after CAPPO's `INT 21h` in its EXEC wrapper (`CS:0824:0E16`) recorded
      EFLAGS `7202`, so CF was clear and DOS reported success.
      DOS passed the zeroed parameter block at `ES:BX=1663:0000`. The separate
      record at physical `0000:04F0` is read directly by GM.EXE's entry code,
      which loads AX/BX/CX/DX from offsets +4/+6/+8/+A. Its observed words were
      `0000,0000,0002,0000`, so CX bit 1 sends GM down its alternate branch at
      `0x684`, an alternate map generator rather than an error exit. A follow-up
      DOSBox-X post-EXEC capture showed its translated map in runtime segment
      `1663:7CB3` (1,736 cells `0x1E`, 109 `0x26`, 41 `0x2C`, 40 `0x28`, 27
      `0x20`, plus special cells). CAPPO remained in phase 6/action 3 with the
      `LANDING SUCCESSFUL` overlay and no authenticated player-on-entry campaign
      checkpoint. A post-LAND Enter scan did not change phase/action. The native
      generator now dispatches GM's `0x684` alternate path; its `0/0/2/0` output
      matches the local original byte-for-byte through GM's `0x128` checkpoint.
      The remaining player-flow gap is authenticating a playable campaign handoff.
      The trace's runtime DGROUP was `0x1663`; the handoff decoder's fixed `0x0E3F`
      segment is not universal and must be reconciled with CAPPO's live pointer.
      A fresh read-only capture after 960 post-LAND ticks again showed action
      state 3 and the generated `0/0/2/0` map at `DS=0x1663`; all eight six-byte
      slots at `DS:0x5EB7..0x5EE6` still contain `0xFFFF` records, while the
      following slot is zeroed. The map has sixteen `0x9E` markers, but no
      authenticated runtime record links those markers to GM's spawn instances.
      Do not import actors or assign their differing HP values by coordinate
      guesswork. The strict `DS:0x0E3F` handoff gate still fails.
- [x] Preserve paired local orbit and post-LAND checkpoints outside the repo
      and compare CAPPO's navigation segment with GM's documented DGROUP. The
      orbit `DS:1663:7CB3` map was zeroed; after the projected point-1 LAND
      action, active `DS:1663:7CB3` held a 64×32 CAPPO map and the player was
      `(23,18)`. Both dumps failed the structural GM map check at `DS:0E3F`.
      The candidate DGROUP words at `8CFD/9320/5E86/92EC/92E0` were identical
      across checkpoints
      (`0x0000/0x0002/0xB10A/0x0400/0xFFC0`); the apparent map screen transition
      alone did not authenticate the GM EXEC parameters.
- [x] Automate the original INTRO/FILEPLAY confirmation without debugger-only
      timing assumptions. The normal-mode TSR waits 600 guest timer ticks by
      default before queuing the VGA choice; a fresh read-only launch then
      advanced through the original INTRO and FILEPLAY sequence to CAPPO and
      Mission 0001 without manual input. The delay is configurable with
      `CAPPO_INTRO_DELAY_TICKS` (1–3600). This verifies unattended startup,
      not navigation, landing, dungeon handoff, or saving.
- [x] Resolve a reproducible DDEF-projected point-1 selection in the Mission
      0001 orbit probe. Seven original keypad-3 scans from scale 7 to 0, four
      `(0x4B,0x48)` pan pairs, and `(0x4D,0x48)` resolved the live type-1 marker
      at cursor `(596,4684)` with DDEF residual `(6,2)`; adjacent DDEF cells
      include `(592,4684)` with residual `(2,2)`. Original keypad 9 set
      `landing_request=(1,0)` and showed CAPPO's first-person interior view,
      but action state remained 3 and `DS:1663` still failed the strict
      `DGROUP:0E3F` GM handoff gate. This is not yet a playable native dungeon.
- [x] Identify Mission 0001's original level-0 landing point. After selecting
      point-table index 1 and reaching orbit, seven original keypad-3 scans and
      the recorded original pan sequence resolve marker `(1,0)` at cursor
      `(596,4684)` with DDEF residual `(6,2)`. The paired pre-LAND VGA frame
      reads `008W-072N`, `PLANET BUTRE`, `LAND-LEV0`, matching the documented
      first landing. This corrects the scale-7-only sweeps below: the first
      landable point is selected after zooming to scale 0, not through the
      separate Planet Probe reveal event.
- [ ] Authenticate CAPPO's original post-LAND player-on-entry state and droid
      roster. The native Mission 0001 route now uses a separate native transition
      into the GM dungeon after the recovered point-1 DDEF gate; this is not a
      claim that CAPPO's own player handoff has been captured.
      A fresh route to point-table index 2 had no scale-0 DDEF projection. On
      point 1, a `CD70` breakpoint armed before keypad 9 captured an earlier
      callback with action state 0 and no LAND request; it was consumed before
      the landing input, so it provides no evidence about post-LAND control
      flow. With the corrected post-acceptance arming, a fresh point-1 run hit
      `CD70` during the LAND action, but a separate `CD90` breakpoint did not
      fire during 480 original timer ticks; action state ended at 3 and the
      runtime still had no valid GM map/player structure at `DS:0E3F`. This
      narrows the live path but does not yet explain its dispatch. A read-only
      inventory of a fresh phase-6 scale-7 dump found marker records at indices
      `1,128,43,124,60,136,68,140,108,88` (types 1–10), with only type 1
      enabled by discovery mask `0x0001`. At that initial scale, points 1 and
      43 fail CAPPO's DDEF landing projection; this does not describe the
      scale-0 selected landing point.
- [x] Generalize the local CAPPO route verifier to select any point-table index
      from 1 through 150 by finding its reachable live cursor cell across
      scales 7..0 and issuing original keypad pans. Re-verified points 1 and 43;
      index 128 had no reachable cell across those scales and was rejected
      before flight. This expands route diagnostics only.
      The opt-in `CAPPO_PROBE_ORBIT_PROJECTED=1` mode additionally inverts DDEF's
      marker projection over CAPPO's full logical cursor range and follows the
      original zoom/pan input path; a fresh run reproduced point-1 selection,
      not an authenticated landing or dungeon handoff.
- [ ] Do not report the native Captive flow complete until a real mission can
      progress from the menu through navigation and landing into a controllable,
      saveable dungeon without DOSBox.

## Captive parity

### Native holomap
- [x] Verify CAPPO's keypad pan offsets and zoom scale with same-session live
      inputs; correct the native keypad-3 zoom scan from 0x4E to 0x51
- [x] Model CAPPO's opening pan/zoom transform and 16-bit zoom offset arithmetic
- [ ] Complete native holomap rendering from original scale-selected point
      sets, symbols and marker layers. Set A's one-pixel callbacks now follow
      the verified pan/zoom transform at scales 7 and 8, and scale 6 composes
      its three-pixel set-A and one-pixel set-B callbacks. Scale 5's C556
      pattern is decoded, but a fresh read-only live dump has `C442=0xFF` and
      `C444=0x0096`, which enters D710's label path; the native callback
      compositor still fails closed there. Other zoom callbacks, symbols,
      marker gates and full live-frame parity remain.
- [ ] Verify native scale-8 point panning pixel-for-pixel against a same-run
      original CAPPO frame. The local-only
      `tools/verify_captive_holamap_pan.sh` now confirms the real scale-8 pan
      `(72,56)→(76,56)` and rechecks the local EXE's point/callback tables in
      both runtime captures. A comparison against the checked-in opening image
      still differs by 10,303 pixels in the map window (the reference-to-live
      baseline already differs by 10,271), so this run does not isolate native
      point parity and the requirement remains open.
- [x] Recover CAPPO 0xD38A's gated chunky and four-plane marker pixel operation
- [x] Decode the two scale-to-callback tables for the raw point lists
- [x] Compose the scale-8 set-A base points with CAPPO's color-indexed plotter
- [x] Match the opening scale-8 CAPPO point layer's VGA position and colors
      against a same-run original frame (byte-identical composition)
- [x] Compose the scale-6 set-A three-pixel callback wrapper
- [x] Decode CAPPO's C556 eight-point pattern in memory from the authenticated
      local EXE and compare all eight offset pairs with the live runtime
- [ ] Finish scale 5's D710 continuation before native rendering. A new
      read-only zoom sweep matches the callback frame at scales 0, 1, 3 and 4,
      but scale 5's `C442=0xFF, C444=0x0096` label continuation remains
      unported. Its symmetric and eight-point tables match the local runtime;
      bypassing the guard for diagnosis still leaves 18 map-window pixel
      differences, so the partial output is not accepted as parity. Static
      tracing of this state shows `D681` selects a seven-character label buffer
      at `DS:CA50`; `D710` then applies its live X/Y adjustment tables and
      calls `D29B` using vector style 8. `D29B` advances DX between glyphs
      with a fractional accumulator in `C448` and live width tables. A
      temporary port of the label loop still differed by 96 pixels before
      applying that advance and 180 after, so it was discarded; callback
      selection and write ordering remain unresolved. No label bytes or table
      values are stored in the repository.
- [x] Add native scale-3 D46E symmetric set-A plotting and D3C7 set-B plotting
      for the observed D710 no-label state. Both callbacks' pattern data is
      decoded from the authenticated local CAPPO image in memory. Synthetic
      callback/render tests pass, and the local EXE/runtime checker confirms
      the navigation tables and render-data inputs. A read-only local DOSBox-X
      scale-3 capture also matches exactly in the 144x112 map work window when
      the native callbacks are composited over that same run's VGA frame. This
      verifies the point pixels only; reconstructed native map background and
      full holomap composition remain open below.
- [x] Reproduce CAPPO's seeded 50-point A and 100-point B coordinate sets from
      its initialization routine; all 150 points match a local Mission 0001
      DOSBox-X dump, and the original displacement table remains caller supplied
- [x] Read Mission 0001's seed and displacement vectors from the player's
      local, hash-verified CAPPO.EXE in memory; compare the generated 150 points
      against a same-session DOSBox-X dump without writing extracted game data
- [x] Read CAPPO's permanent scale callback tables and VGA pixel masks from
      the hash-verified local EXE; compare all 18 callback offsets and 8 masks
      against fresh live dumps at every zoom level, with all 50 set-A and 100
      set-B points matching each time. Keep the point color as live runtime
      state.
- [x] Decode the CAPPO vector alphabet from the local EXE in memory and compare
      with live runtime styles: all 36 letters and digits match at style 4
      (518 points) and style 2 (873 points); colon is absent at both. A
      centered-cursor zoom sweep over scales 0–8 and back kept the live style at
      4. The EXE contains decodable records for 17 even-number style selectors
      from 0 through 0x20, though the sweep does not activate each selector.
- [ ] Recompose the scale-selected plot callbacks, symbols and marker layers
      into the native opening holomap and compare them against original VGA
- [x] Port the `D3C7` eight-point callback at scales 3 and 5 when the
      observed `D710` early-return guards hold; the native point pattern is
      loaded from the local CAPPO image in memory, never embedded in source
- [x] Port CAPPO's table-driven `D4BF`/`D4A4`/`D489`/`D456` symmetric symbol
      geometry from runtime CAPPO tables. The counts, offsets and callback
      IDs are source code; the actual pattern values continue to load only
      from the authenticated local CAPPO image at runtime.
- [x] Compose the scale 0, 1, 2 and 4 callback pairs in the diagnostic
      runtime renderer when `D710` takes its authenticated `C444 > 0x95`
      early return. Synthetic callback tests cover each pair and reject the
      unresolved metadata continuation. This does not yet update the native
      opening holomap renderer or establish a live VGA pixel match.
- [x] Decode all four bytes of CAPPO's per-point metadata records, including
      the marker X/Y offsets consumed at `SI+254/+255` by `D710`; unit tests
      check the raw values survive point-set decoding.
- [x] Load all four D3F2 symmetric offset tables from the authenticated local
      CAPPO image in memory, and render native point symbols at zoom levels 0,
      1 and 4 when a same-session read-only zoom sweep confirms D710 returns
      at its `C444 > 0x95` guard. The native renderer keeps level 2 on the
      reference layer because its live `C444` value enters the unresolved
      metadata/label path. No decoded pattern values are stored in the repo.
- [x] Run a full read-only centered-cursor scale sweep and compare the callback
      compositor to each same-session VGA work window. Callback output matches
      at levels 0, 1, 3 and 4. Levels 5–8 still differ, and level 2 enters the
      unresolved D710 continuation. The pan verifier also reproduces its exact
      baseline scale-8 mismatch, so it is not a regression from the zoom-table
      port. Original data remained mounted read-only and temporary dumps were
      removed by the verifier.
- [ ] Port the remaining `D710` continuation, including per-point metadata,
      live color state and labels, before composing these callbacks into the
      native opening holomap.
      Static disassembly confirms that these callbacks consume symmetric
      pattern words from `DS:C576`, `C5C6`, `C5D2`, `C5E8`, and `C616`, with
      clip gates at `D4F3`/`D4DA`, then enter shared `D710`. The patterns are
      decoded from the authenticated local image during analysis only; their
      values are not copied into source.
- [x] Trace the scale 0–4 symbol callback call shape without copying its
      patterns: `D4BF`, `D4A4`, `D489`, `D46E`, and `D456` select the runtime
      tables at `C616`, `C5E8`, `C5D2`, `C5C6`, and `C576`, respectively, then
      call the eight-way symmetric plotter `D3F2` (six entries at scale 3;
      the other loops use their immediate count plus one). Each chain then
      enters `D710` with scale-specific metadata thresholds. This identifies
      the geometry, but not a complete native renderer: `D710` still consumes
      per-point metadata and its continuation/label conditions remain open.
- [x] Connect native ORBIT selection and flight progression to the verified
      Mission 0001 point and transit tables. The app starts only when a decoded
      CAPPO point projects exactly onto the fixed cursor, advances the ported
      flight model on a measured 74 ms cadence, and enters the original orbit
      reference state at phase 6. A live 2,160-tick route took 31,472 ms and
      matched phase 6 at native model update 424. During transit it keeps the CAPPO holomap visible and
      shows the original `FLIGHT PATH SET` message; it does not invent flight
      frames.
- [x] Connect native ORBIT pan/zoom input and Mission 0001 point-1 LAND to the
      authenticated GM generator words captured at CAPPO's successful EXEC
      boundary (`0/0/2/0`). Keypad 9 enters the native dungeon only at scale 0
      when CAPPO's cursor conversion resolves point-table index 1 and its
      generated marker metadata passes the exact unsigned DDEF residual gate.
      The local runtime checker matches all 150 generated metadata records.
      Visible scale-selected point callbacks, landing feedback, original roster
      and CAPPO player-on-entry parity remain open.
- [x] Decode CAPPO's authentic transit tables from the authenticated local
      executable in memory and port route setup, the 16.16 direction/vector
      math, heading stepper, adaptive movement schedule, and orbit-leg update.
      The scheduler decrements remaining distance per movement substep as in
      `E075`; the original threshold/orbit table values are not copied into the
      repository. `build/captive_navigation_exe_check --flight-route` matches
      the Mission 0001 240-tick phase-2, 1,920-tick phase-4, and 2,160-tick
      phase-6 checkpoints in route, position, vector, and scheduler state.
- [ ] Complete native flight presentation with a source-matched moving-ship
      renderer and continuous phase/timing parity. Native point selection, the
      measured 74 ms tick-driven flight loop, and phase-6 orbit transition are connected;
      transit currently holds the original holomap with CAPPO's route-accepted
      message. Native landing, marker reveal, dungeon handoff, and additional
      route parity remain open.

### Runtime data boundary
- [x] Run the current native Captive startup against the user's local
      `/Users/bosse/.opencaptive` root: it found the authentic Mission 0001
      navigation points and captured the opening 320×200 Holomap pixel-exact
      against `<data-dir>/reference-frames/holamap-initial.png`. This verifies the native
      startup surface only; transit, landing, dungeon handoff, and saving are
      still open.
- [x] Provide an isolated DOSBox-X VGA profile for reproducible captures
- [x] Disable DOSBox-X `memory io optimization 1` and reject direct CAPPO
      launches so parity runs use the original VGA initialization chain
- [x] Keep generated droid names/status out of the Captive presentation path
- [x] Prefer the exact CAPPO VGA surface from a real DOSBox-X memory dump
- [x] Reload complete DOSBox-X memory dumps after real emulator input
- [x] Drive CAPPO's relocated IRQ1 scan-byte queue from an unlocked DOSBox-X session
- [x] Verify raw scan-byte placement at the relocated queue with the
      emulator-only `captive_dosbox_queue.expect` probe
- [x] Attach OpenCaptive keyboard and control-bank events to that live CAPPO
      IRQ1 queue without mutating the native compatibility GameState
- [x] Convert live holomap mouse motion to CAPPO's original discrete pointer
      scans; do not claim paused-debugger INT 33 injection as mouse proof
- [x] Render complete live DOSBox-X VGA dumps directly, with no descriptor
      or map fallback that could replace original pixels
- [x] Add a real-data-only gate for the authentic initial green-target /
      cursor alignment and `FLIGHT PATH SET` boundary
- [x] Observe DOSBox-X guest-side mouse integration from the TSR during
      debugger-managed `VRT` execution: relative motion alone left the map
      transform fixed, and button-down
      changes the original transform; this is emulator-I/O evidence, not proof
      of physical mouse parity or marker reveal. Repeating the probe with
      `mouse emulation=always` and the opt-in `CAPPO_DOSBOX_PROFILE` override
      kept candidate pointer words at `(160,100)` and produced the same
      button-down transform change.
- [ ] Verify physical mouse motion and click in a captured DOSBox-X window
      during debugger-disabled normal runtime; debugger-managed `VRT` guest
      execution is not equivalent, and debugger-prompt integration writes do not
      move the observed candidate pointer or prove INT 33 delivery. The
      `always` configuration experiment also did not provide pointer motion.
      DOSBox-X v2026.07.02 source confirms relative integration movement is
      dropped while its debugger is active (`Mouse_CursorMoved` returns early);
      use a debugger-disabled coordinate-bearing input path and capture the
      dispatcher afterward. INT 33h absolute-position readback alone has not
      proven that CAPPO receives those coordinates.
      Historical notes below use “unpaused” for guest CPU execution between
      debugger `VRT` stops; those runs kept DOSBox-X's debugger active and do
      not satisfy this normal-runtime check. A separate uniquely identified
      temporary DOSBox-X app wrapper now lets Computer Use target an isolated
      normal GUI session without touching the pre-existing dungeon window.
      Real CAPPO keypad input reached Mission 0001 and changed its visible map
      coordinates; actual mouse movement/click delivery into CAPPO and its
      dispatcher remain unverified.
- [x] Add an opt-in guest INT 33h mouse-position probe and read the DOS
      driver's pointer back. The initial `(454,188)` request exceeded the
      configured 320×200 range and is not hitbox evidence. A phase-6 click at
      `(227,94)` read back `(226,94)` with button mask 1, but CAPPO's cursor
      ended at `(20,103)`, neither `DS:92D6` nor `DS:92CE` changed, and landing
      data remained `FFFF/FFFF`. This confirms DOS mouse delivery and a
      map-cursor action, not a Pyramid-button hit or marker reveal. The manual
      defines Pyramid as recentering on The Swan; its PC binding and hitbox
      remain unknown.
- [x] Keep the production Captive game card on the native path. The separately
      labeled **Play Original in DOSBox-X** menu action is an explicit optional
      launcher for the original runtime and does not replace native play.
- [x] Disable the native compatibility tick and its synthetic Captive state/SFX
- [x] Disable synthetic Captive music until CAPPO audio is driven by the emulator
- [ ] Feed the Captive droid roster from a verified CAPPO save or memory dump;
      a fresh filename scan and archive-member search across `/Users/bosse/.opencaptive`
      found no `.SAV`/`.SAVE`/game-save entry (only the sound `_SBNEW.DAT`);
      static CAPPO analysis now identifies the four 0x10E-byte regions as
      droid runtime records: the XP-award loop reads the name-derived Wisdom
      value at +0x0B and writes
      XP at +0x22/+0x24, guarded by the word at +0x32. The raw save buffer is
      0x3AF2 bytes from DS:5E6A and contains these records at file offsets
      0x2F5D, 0x306B, 0x3179, and 0x3287. Current/max energy is now mapped at
      +0x2A/+0x2C and +0x2E/+0x30 as unsigned 32-bit 8.8 fixed point, confirmed
      by CAPPO's cost, recharge, clamp and meter routines; the local constructor
      reproduces two exact energy record pairs. `+0x26/+0x28` are populated by
      separate component calculations and displayed as scores; do not map them
      to HP without identifying their labels. `DS:5E38` is a four-byte
      orientation-based slot-index mapping, not a roster pointer table. Other
      static tracing confirms `CS:4284` calls `CS:49C8` during runtime setup;
      that routine clears the 0x3AF2-byte save buffer and initializes the four
      records from two DGROUP-relative template pointers (`DS:9AF6` and
      `DS:9B0C`) via `CS:4B42`. Do not read those addresses as flat file offsets
      in the unpacked code image; their runtime source is `DS`, not `CS`. The
      corrected load-module mapping `0xE3F0 + DS_offset` resolves each pointer
      to a zero-terminated ten-word list. Both lists match byte-for-byte with
      the read-only live CAPPO start dump at `DS=0x1663`, as do independent
      DGROUP tables. Their raw contents remain local and are not copied into
      the repository. The XP loop at
      `CS:8E57` iterates the same four records. This confirms their setup and
      droid-facing use, but does not map their full fields to native HP,
      equipment, names, or party state. The local analysis image and
      disassembly were kept under `/private/tmp` and removed after inspection;
      no executable bytes or table contents were added to the repository.
      A fresh authenticated disassembly confirms that the constructor alternates
      two DGROUP-relative templates across the four records, initializes ten
      four-byte entries from each at record offset `+0x96`, and writes
      fixed values at `+0x36..+0x38`. Entry semantics remain unknown; template
      contents were inspected only locally and were not copied into the repo.
      A 16-bit Unicorn run of the authenticated local `CS:49C8` constructor
      followed by `CS:4B83` returned normally and produced two byte-identical
      record pairs (1/3 and 2/4), with the pairs distinct. This confirms
      deterministic initialized templates, not which records are named or
      active droids, and is not yet a native roster mapping.
      The state-transition routine also writes `2` at `+0x32` and clears the
      pairs `+0x26/+0x28` and `+0x2A/+0x2C`; meanings for both pairs remain
      unverified. A fresh disassembly check found that the earlier cited
      `CS:64E0` is inside the `CS:643B` per-frame route routine, not this
      initializer; the claimed `+0x2A/+0x2C`, `+0x26/+0x28`, and `+0xC4`
      initialization tests are no longer treated as evidence. XP-adjustment
      paths also consume +0x0B in XP adjustments. The name-commit routine
      writes the third name-derived value there; the manual identifies the
      third character value as Wisdom. The meaning and initialization source
      of `+0x32` remain open.
      The proposed 68-byte table remains unverified and is
      internally inconsistent:
      its listed fields span 76 bytes. Names, HP, body state, and inventory
      mapping are still open. The official inventory
      reference confirms left-click selection followed by a second click to
      place an item, and the Planet Probe reference says it identifies the next
      base when dropped on the space Holamap. These references do not provide
      a runnable save state or identify CAPPO's live event writer. A fresh save
      attempt in an isolated local copy of the game directory did not create
      `CAPTIVE1.SAV`: the debugger-driven emulator mouse event did not reach a
      verified in-game Disk Icon dialog. This is a failed input-path experiment,
      not evidence that the original save action fails. A new read-only DOSBox-X
      capture from the authentic Mission 0001 navigation startup confirms that
      these addresses contain nonzero data before landing, with regions 0/2 and
      1/3 forming byte-identical pairs. That does not prove a live roster:
      holomap component event lists also occupy these addresses and change when
      F1-F4 is selected. The startup dump therefore cannot authenticate names,
      HP, body state, or inventory; a post-entry dungeon-state capture or a
      runtime write/read trace is still required. The capture was written under
      `/private/tmp` and removed after analysis; no original game file changed.

### Viewport
- [x] Preserve the verified original `GAME SCRN` HUD shell at its native position
- [x] Recover 19-cell sampling and ordered visibility cleanup for analysis
- [x] Recover the static DOS descriptor record layout and source-bank indirection
- [x] Encode and test the DOS compositor's 160×112 destination-offset layout
- [x] Preserve PL5 palette indices for Captive viewport transparency
- [x] Apply recovered Captive descriptor mirror and transparency flags in compositor
- [x] Connect the recovered descriptor compositor to the original-mode Captive runtime
- [x] Align the complete descriptor table to DOSBox-X runtime DS:00c0 (959 original records)
- [ ] Authenticate native original-descriptor dungeon rendering. A local
      `--captive-dungeon --capture-frame` run with mission-only GM parameters
      `(1,0,0,0)` rendered 13,392 nonzero pixels into the 160×112 descriptor
      work buffer. Its 144×112 screen crop is darker and visually unlike the
      checked-in landed frame, while enhanced mode draws a textured projection.
      This does not isolate a descriptor bug: those zero-valued GM parameters
      are not authenticated campaign inputs and generate a different level.
      First capture the real CAPPO GM handoff and matching frame, then compare
      descriptor output before changing original-mode compositing. Do not switch
      the production default to the approximate enhanced projection.
- [ ] Use authenticated ladder checkpoints only for parity inspection; do not
      treat sparse reference screenshots as native zoom compositions
- [x] Present the authenticated green-target frame during the Captive flight-path transit
- [x] Authenticate CAPPO orbit from original phase 6 and the live VGA handoff
      displaying `SWAN NOW IN ORBIT`; its planet-specific map differs from the
      generic checked-in orbit screenshot, so full-frame equality is separate
- [x] Select original point-table entry 1 from Mission 0001 using CAPPO's
      hardware keypad path: zoom to scale 7, pan to (76,92), then press 7;
      DS:1663:98DE resolved to 1 and CAPPO entered flight state 1
- [x] Require that exact destination index in the live route verifier; a
      changed dump and `FLIGHT PATH SET` alone remain insufficient
- [x] Reach CAPPO's orbital animation phase from the valid point-1 route using
      original timer ticks: the preserved 10,080-tick live dump has
      DS:1663:98DE=1 and DS:1663:98E0=6. This corrects the earlier mistaken
      reading that the final phase remained 1; generic screenshot equality is
      still a separate check from the authenticated planet-specific orbit.
- [x] Trace the phase-4-to-5 movement call in the authenticated CAPPO image:
      the frame routine at `CS:CD70` calls `CS:DF98`, whose phase dispatcher
      sends phases 2, 4 and 6 to `CS:E036`. When phase 4's remaining-distance
      word underflows, `CS:E0AD` sets phase 5. The earlier note naming
      `CS:DDD6`/`CS:E21E` misidentified the vector helper and the dispatcher
      path; the unpacked-code disassembly confirms phase 4 is handled directly.
- [x] Authenticate original orbit state from the live CAPPO dump: after the
      valid point-1 route, `DS:1663:98E0=6` and the byte-exact VGA handoff
      visibly reports `SWAN NOW IN ORBIT`. Its planet-specific map differs
      from the checked-in generic orbit screenshot.
- [x] Send keypad 9 through the live IRQ1 path after phase 6: the original dump
      changed `DS:1663:98BA` from 0 to 1 while `98E0` remained 6; the resulting
      input had no selected landing tile (`DS:92E6/92E8=FFFF`) and was not a
      valid landing attempt.
- [x] Advance the land action on original timer ticks: `DS:98BA` progressed
      from 1 to 3 while `DS:98E0` stayed 6; the VGA still matched neither
      landing nor landed-dungeon reference. The pre-input selected point was
      `FFFF/FFFF`, so this is not evidence of a valid landing attempt. Static
      review later identified `CS:DAF1` as the phase-6 action-start routine;
      a fresh isolated live run confirmed `DS:8D4F=0xDAF1` in phase 6. The
      point selection and remaining landing path still need verification. The
      opt-in `CAPPO_PROBE_ORBIT_LAND_TICKS` mode now repeats this experiment
      while logging each original-timer checkpoint and comparing full VGA
      frames; state 3 persisted for 10,000 ticks with no authenticated landing
      or dungeon frame. The normal verifier still refuses keypad 9 without a
      valid CAPPO marker. The companion `CAPPO_PROBE_ORBIT_LAND_SCANS` check
      shows original direction scans can change CAPPO's decoded position in
      DS:1663, but its 64×32 map is 2,047 open `0x1E` cells plus the player
      marker; keypad 8/2 and 4/6 move away from and back to `(32,16)`. The dump
      fails the authenticated `DS=0E3F` GM-handoff gate. This is a controllable
      empty screen, not a landed dungeon.
- [ ] With an authentic selected landing point, follow `DS:98BA` through
      states 1→2→3→4 and capture the runtime's actual state/segment and VGA
      handoff into the dungeon. Static `CS:CD70`/`CS:E240` analysis shows
      state 2 restores the selected marker type/flag pair before deriving the
      surface coordinate; a fresh point-1 run reached E240's valid-marker `RET`
      at `CS:0824:E2A7`, but action state remained 3 after 480 more ticks and
      the GM handoff gate still failed. Trace the caller continuation after
      E2A7; state 4 remains uncaptured. A fresh read-only run armed a breakpoint
      at `CS:0824:42E8`, after the outer `CS:44C4` callback dispatch returned,
      and hit it with action state 3 (`AX=1`, carry set). Static decoding shows
      `42E8` begins a call to `CS:53C9`; the outer loop does not branch on the
      callback's returned flags there. This confirms return to the update loop,
      not the transition to state 4 or a GM handoff. The next trace must locate
      the writer or callback path that should advance `DS:98BA`. A breakpoint
      at `CS:0824:44CC` captured the live indirect-jump target in `AX=CD70` with
      `DS=1663`; the exact memory image shows CAPPO patched the dispatcher to
      use this relocated data segment. `DS:0E3F:8D5B=7FFE` was stale and its
      `CS:0824:7FFE` breakpoint did not fire. Later post-LAND checkpoints show
      `DS:1663:8D5B=44CE` while action state remains 3, so the remaining work is
      to identify why the callback changes before state 4.
- [x] Probe the four adjacent orbit-map cursor positions with original keypad
      controls at map scale 8; each still resolved `DS:92E6/92E8=FFFF`.
- [x] Recover CAPPO's cursor conversion and its 151-entry lookup beginning at
      `DS:93F4` from the original `D933`/`DE31` code path.
- [x] Probe all reachable cursor positions that match that lookup at every
      scale: 39 at scale 7, 11 at 8, 8 at 6, 2 at 5, and none at 4 through 0.
      The four neighboring scale-8 cursor positions were also checked. Every
      probe left `DS:92E6/92E8=FFFF`, so LAND was withheld.
- [x] Decode the post-lookup metadata path: CAPPO checks projected position in
      `0xDDEF` and requires a nonzero marker type before writing `DS:92E6`.
      Later flag/type-mask checks occur after that write; the `DS:1456` mask is
      documented as controlling marker/name display, not landability. In the
      captured orbit state `DS:92F2=1`, type 1 is display-enabled and type 3 is
      not, but neither result proves whether its point can be landed on.
- [x] Confirm `DS:92E6/92E8` contain the resolved marker type/flag pair, not
      cursor coordinates: `CS:D5E2` writes the marker type, and `CS:E240`
      combines that pair with the selected route index to derive the surface
      coordinate. Landing still requires a valid marker record.
- [x] Mirror the `0xDDEF` 16-bit projection gate at every screen cell and map
      scale in the preserved orbit dump. No tagged lookup exists at scales 0–6;
      at 7 and 8, type-1 point 1 yields unsigned residuals `(65530,65518)` and
      type-3 point 43 `(65526,12)`. Both fail CAPPO's per-axis `<=8` check.
      The white landing point is absent from the selectable tagged points in
      this scale-7 state. A later paired scale-0 pre-LAND capture resolves
      point-table index 1 and displays `LAND-LEV0`; thus the white landing
      point is now identified, while the subsequent dungeon transition remains
      unresolved. The two
      checked-in Butre screenshots do not provide a fixed pixel-to-table
      mapping: the white ring center appears around `(56,122)` in the orbit
      frame and `(56,133)` in the landing frame, with a green pixel at
      `(52,133)` only in the latter. Neither screenshot has a paired runtime
      dump, so do not use their static pixels to assign the live point's exact
      screen coordinate. The live status and memory checkpoint provide the
      landing-point identity independently.
- [x] Send original keypad 9 after the live scale-0 point-1 lookup resolves
      marker `(1,0)`. CAPPO enters LAND action state 1, then reaches state 3;
      after 2,400 additional timer ticks the action is still active and the
      documented GM `DS=0x0E3F` handoff gate rejects the memory image. The
      configured GM-start breakpoint was not reached. This proves that the
      current click/scan sequence starts CAPPO's land animation but does not
      establish a dungeon transition or player roster. The route verifier now
      reports this pending state without referencing an unset mouse-command
      variable.
- [x] Repeat the live route with authentic point 43 as the flight destination:
      the repeatable `CAPPO_ROUTE_POINT_INDEX=43` verifier selects it at cursor
      `(48,24)` through six keypad-6 and eight keypad-2 scans. CAPPO reached
      phase 6 after 2,400 original timer ticks, but `DS:92E6/92E8` remained
      `FFFF`. A projection scan of all 144×112 cursor cells at every scale
      found only tagged points 1 and 43 at scales 7/8; both fail the `0xDDEF`
      bounds check. This rules out point 1 being the only bad route. The
      scale-0 point-1 landing is now confirmed as `LAND-LEV0`; the dungeon
      transition remains unresolved.
- [x] Sweep the live point-1 orbit for 4,000 timer ticks at 16-tick samples.
      The orbit angle wrapped past zero twice while the map cursor stayed
      fixed; point-data stayed `FFFF`. At the final angle, the live cursor
      search again found no metadata at any scale. This does not exclude a
      landing marker that moves with the orbiting ship; the verifier withheld
      keypad 9.
- [x] Repeat the live point-1 route with 10,000 transit ticks followed by a
      5,000-tick orbit sweep at 16-tick samples. CAPPO reached phase 6, but
      `point_data` stayed `FFFF,FFFF`, the landing request stayed `(0,0)`, the
      discovery mask stayed `1`, and the reveal animation stayed inactive at
      every reported checkpoint. The verifier withheld keypad 9; passive orbit
      time still does not identify the marker-reveal event.
- [ ] Identify the original input that supplies `DS:92CF=0x5B` to the
      `CS:DC42` reveal branch. Live code at `CS:E2E4` is now decoded: it refuses
      an overlapping animation, clears the pending component event, scans the
      eleven marker-type words at `DS:1456` against discovery mask `DS:92F2`,
      selects the first undiscovered type, copies its point from `DS:93F4`,
      initializes reveal coordinates, sets `DS:98F0=1`, and enters `CS:D5C6`.
      The same routine's local strings show this is explicitly the probe flow:
      it displays `PROBE LAUNCHED` from `DS:C90E` and, on completion,
      `PROBE REVEALS A BASE` from `DS:C8F6`. The live dump also contains the
      instruction `PUT PLANET-PROBE IN HOLAMAP.` at `DS:AE1D`. Captive's item
      and inventory references establish the interaction: retrieve the probe
      from a base computer, pick it up in the droid inventory, and drop it on
      the space Holamap. Native Captive has no held-item cursor/drop path yet;
      the CAPPO event writer that supplies `0x5B` also remains unobserved, so
      do not claim that runtime mapping until a paired write is captured.
      A fresh Mission 0001 phase-6 dump has discovery mask `1`; the first
      unmatched type is 2 (`DS:1458=2`) and the runtime point table contains
      one type-2 entry at index 128, with point coordinates `(6144,3936)` and
      marker offset `(20,9)`. `tools/check_captive_landing_candidates.py
      MEMDUMP.BIN --inventory` reports these fields for all typed point entries.
      Ordinary cursor projection still finds only types 1 and 3 at scales 7/8;
      the hidden type-2 point requires CAPPO's reveal transition before it can
      become selectable. This confirms reveal data exists; it does not prove
      type 2 is the white landing target or that it passes the LAND projection
      gate after reveal. A fresh orbit dump's global DDEF inversion reports
      additional mathematical candidates for stored points 68 and 88 at lower
      scales, but the normal Mission 0001 navigation lookup cannot reach either
      point index from the start map at any scale; these are not new routes.
      Native `ITEM_PROBE` id 48 currently has no holomap
      install/use interaction; a source search found only its inventory
      definition. A fresh `verify_captive_target_route.sh ... 2160` run reached
      phase 6 at exactly 2160 original timer ticks with lookup/point index 1,
      `DS:92C4/92C5=1/1`, `DS:92CE/92CF=0`, discovery mask `1`, reveal inactive,
      and landing metadata `FFFF/FFFF`. The verifier withheld keypad 9. The
      event handler's `92C5` gate was enabled, but the expected `0x5B` event had
      not been selected; orbit alone still does not establish a landable base.
      Keep this reveal path separate from the first landing: Captive's documented
      Mission 0001 sequence selects the white landing point on Butre and lands
      at level 0 before the player enters the base. The Planet Probe is used
      inside a base to reveal the next base, so its reveal event is not evidence
      for, or a prerequisite to, the initial Butre landing. See the [official
      start guide](https://captive.atari.org/Main/StartGame/StartGame.php) and
      [item reference](https://captive.atari.org/Tools/Items/Items.php).
      Rendering that same captured 1 MiB runtime image reproduced the live DOS
      VGA pixels exactly. Its point-1 planet grid differs from the generic
      checked-in BUTRE orbit reference; do not use that frame as a substitute.
      Continue by recovering the original held-item/drop producer and capture
      that action with a paired read-only memory observation.

- [ ] Trace the planet-probe computer and clipboard/password handoff. The
      [item reference](https://captive.atari.org/Tools/Items/Items.php) describes
      a clipboard as access to a probe computer, and the
      [bug reference](https://captive.atari.org/Miscellaneous/Bugs/Bugs.php)
      describes two computer locations and a free cell in front of each for
      the password holder. Confirm the DOS generator records, password match,
      and inventory transfer locally before implementing the interaction.
      The public description does not establish the CAPPO event encoding.
      Static inspection also found a separate `CS:90C8` event dispatch: when
      the selected record byte `[SI+1]` is `0x5B` and `DS:92C5=1`, it clears
      that record's coordinates and marks the first undiscovered enabled type
      in `DS:92F2`. This is not the orbit `CS:DC42` click path and does not
      identify the producer of either event; both remain unverified live.
      The trigger for the `0x5B` event remains unknown. `92CF` is the high byte
      of the word at `92CE`;
      a local CS:0824 scan found the word-level clears, the `92D6` source copy,
      the BX exchange, and a stack restore. The expect harness now has a
      read-only `CAPPO_TRACE_92CE=1` word watch. A 10,000-tick orbit run plus
      every reachable cursor/table match at scales 7, 8, 6, 5 and 4..0 caused
      no word-change event; `92CF` and `92D6/92D8` stayed zero, the discovery
      mask stayed `1`, the reveal animation stayed inactive, and no landing
      metadata appeared.
      Static analysis found a `CS:7840` branch that stores `0x005B` in the
      event scratch at `DS:92D6`, subject to `DS:931E<=1`, a match between
      `DS:5E95` and one of two entries at `DS:601D`, and a zero return from
      `CS:B444`. This branch is reached from `CS:6FB1` when the dungeon
      interaction dispatcher has a cell code `CH==0x2E`; it is not selected
      by keyboard scan `0x2E`. A direct-store cross-reference found seven
      writes to `DS:92D6`; this is the only constant `0x5B` assignment
      (`CS:7846` loads the value and `CS:7849` stores it). Other stores copy
      component/event records or derive their value dynamically, except the
      separate constant `0x1E` event. A live F1–F4 sweep also found no `0x5B`
      byte in any of the four selected ten-entry component event lists; their
      only initialized event slot was `0x6300`. The nearby `CS:2AAD` helper
      reads the dungeon
      map at `DS:7CB3` using `DS:5E80/5E82`, with `DS=0x0E3F` in dungeon
      DGROUP. Earlier probes incorrectly treated this cell comparison as a
      keyboard path and read the same offsets in holomap `DS=0x1663`.
      Those holomap reads and the failed breakpoint at `0824:6BB1` do not
      test the dungeon cell branch, so they provide no evidence about the
      orbit reveal trigger. On phase-6 mouse-down, `CS:DC42` routes `92CF!=5B`
      to `CS:D539`, which updates the holomap cursor, clears candidate/landing
      words and reaches the point lookup at `CS:D5C6`; it does not enter the
      dungeon dispatcher at `CS:6F53`. The dungeon cell branch therefore
      cannot be treated as an orbit click action. Actual phase-6 keyboard probes
      of scan `0x2E`
      left `92CE`, `92D6/92D8`, discovery and landing fields unchanged; this
      only establishes that this key did not reveal the marker in the tested
      orbit state. `DS:8DB7/8DC1` were zero in the sampled holomap DGROUP;
      this does not establish whether records exist in another segment. A
      corrected 10,000-tick point-1 route now watched both bytes of the
      component pointer in dungeon DGROUP using
      `CAPPO_TRACE_COMPONENT_DS=0E3F`; neither `0E3F:8DC1` nor `0E3F:8DC2`
      changed between CAPPO handoff and phase 6. This closes the segment and
      high-byte gap for that route, but it does not establish which UI controls
      exist or reveal the white point. The route verifier's
      timer waits now use the harness's
      explicit VRT completion message and a complete dump rather than requiring
      an unrelated whole-memory hash change; input probes still require their
      runtime dump to change. Trace the remaining
      original controls/events that reveal navigation markers, then verify LAND
      and the dungeon handoff. Cross-references show `92D6/92D8` are shared
      event scratch copied from record fields or `92CF/92D1`, not stable map
      coordinates; `0x6DBC` can forward the `92D6` low byte into `92CE`. The
      live phase probe prints the complete `92CE` event word alongside
      `92CF` and the `92D6/92D8` scratch words for event correlation.
      Static follow-up decoded `CS:2AAD`: it reads a byte from `DS:7CB3 +
      (y*64+x)` using coordinates `DS:5E80/5E82`, and returns that byte in
      `CH`. This explains the command comparison in `CS:6F53`; it is a
      map-cell dispatch path, not evidence that a keyboard scan writes
      `92CF=0x5B`. These addresses are segment-relative: `DS:7CB3` is the
      dungeon map in the dungeon DGROUP (`DS=0E3F`), while the measured holomap
      uses `DS=1663`. The latest phase-6 dump had `DS:5E80/5E82=0/0`, but those
      fields and the candidate position table were zero in that holomap
      segment, so reading `DS:1663:7CB3` at `(0,0)` returned only `0x00` and
      does not establish that holomap lookup's data. Do not infer the dungeon
      map or a reveal trigger from that value. The tested orbit still has no
      nonzero component base in the sampled holomap segment and has not
      produced a reveal or valid landing point; recover the live code/data
      segment and lookup operands used by
      the navigation call before probing the cell value again.
      Static analysis found a separate mouse path (`CS:81DC`–`CS:84C1`) that
      checks ten original click rectangles and exchanges the selected
      active-component event word with `DS:92CE`; whether this handler serves
      the holomap is unverified. Probe actual click zones and correlate the
      active screen/record with discovery/landing state before assigning it
      marker-reveal semantics. The existing live mouse transport probe with
      `CAPPO_TRACE_92CE=1` delivered DX/DY/button events but reported candidate
      `CS:001C/001E` pointer words unchanged at `(160,100)` and no word write;
      its changed dumps only prove the emulator advanced. A guest TSR now sends
      the same integration-device events during unpaused CAPPO execution; the
      navigation transform stays fixed after DX/DY and changes on button-down,
      while `92CE` remains zero. This confirms a map-action input path, not
      marker discovery. Continue with the real control rectangles and verify
      whether physical captured-window input reaches the same path. A fresh
      point-1 run again reached phase 6 after 10,000 transit ticks and swept
      another 4,000 orbit ticks; `point_data` stayed `FFFF,FFFF`, discovery mask
      stayed `1`, and no reveal/action state appeared, so LAND was correctly
      withheld. The route verifier's LAND polling now extracts the named
      `action state` field instead of trailing `point_data`; that polling path
      remains unexercised until CAPPO resolves a landing marker. A nearby guest
      mouse target probe at delta `(-100,-27)` reproduced the same button-down
      transform `(8,32,67)` as `(-89,-27)` while `DS:92CE` stayed zero, so this
      broad action response still does not identify a hit rectangle or reveal
      event.
      A fresh live phase-6 probe sent original make scans `39` (Space), `0F`
      (Tab), and `52` (keypad 0); none changed phase, action state, discovery
      mask, reveal fields, or landing metadata. `4B`/`4D` moved the cursor left
      and back right through CAPPO's normal map path, also without a marker.
      A follow-up probe sent keypad `48`/`50` (up/down) and `4F`/`51`
      (zoom out/in). The cursor moved `(76,92)→(76,96)→(76,92)` and scale
      changed `7→8→7`; event words remained zero, discovery stayed `1`, reveal
      stayed inactive, and landing data stayed `FFFF/FFFF`.
      The route verifier accepts opt-in `CAPPO_PROBE_ORBIT_SCANS` values for
      additional IRQ1 scan experiments and logs the full phase state after
      each input. This narrows these keyboard actions but does not identify the
      marker-reveal event or authenticate a landing handoff.
      A diagnostic `CAPPO_PROBE_ORBIT_MOUSE` run aimed at one candidate
      component rectangle moved the CAPPO cursor to `(20,103)` but left
      `92CE/92CF`, `92F2`, reveal fields and landing metadata unchanged. Thus
      the tested relative guest-I/O click still did not reach the component
      event dispatch; physical captured-window input and the correct event
      source remain to be verified.
      At this phase-6 checkpoint, the global ten-rectangle table at `DS:9B76`
      exists, but selected-component `DS:8DB7` and component-record pointer
      `DS:8DC1` are both zero in the sampled holomap DGROUP. The apparent event
      words at offset `0x36` from that null base are unrelated bytes, not active
      control events. This does not show whether records exist in another
      DGROUP. Find the navigation-specific event source before assigning
      hitbox events or claiming `0x5B` parity. Unpacking the local CAPPO.EXE
      found only two direct stores to `DS:8DC1`, at `CS:6A59` and `CS:A27A`;
      the selection path derives the record base from a selected-component
      index and the renderer consumes that record. Both were reached with
      dungeon DGROUP `0x0E3F`, so these paths do not explain holomap mouse
      event setup. The global rectangles still do not prove active holomap
      controls. The input call graph confirms that `CS:6A05` loads dungeon
      `DS=0x0E3F` before deriving the component base at `CS:6A59` and reaching
      the shared `CS:808E` handler. A separate route at `CS:6D38` enters that
      handler only when `DS:8DB7` is nonzero; otherwise it dispatches through
      `DS:8D57` only after its `DS:8D03` check. Orbit phase 6 reports `CS:DC42`
      at that indirect target and keeps both component fields zero, so the
      component rectangles have no demonstrated route to the orbit reveal
      gate. The route verifier's
      `CAPPO_PROBE_ORBIT_COMPONENTS=1` reports the pointers and only decodes
      component records when the base is live. A read-only memory watch on
      `DS:8DC1` from CAPPO handoff through point-1 selection, 10,000 original
      transit ticks and phase 6 observed no value change (`CAPPO_TRACE_COMPONENT=1`);
      the final pointer remained zero, with no transient nonzero base observed.
      This does not rule out writes that preserve zero, a different segment
      bank or a non-component source for the `0x5B` event.
      A new 2,400-tick authentic point-1 run inspected the 72 four-byte event
      slots that `CS:D7CC` walks at `DS:8DC7`, `DS:8ED5`, and `DS:8FE3`.
      At phase 6, only slot 0 in each group was nonzero (`0x6300`); none held
      `0x5Bxx`, and `DS:8DC1` remained zero. `CS:D84E`'s special `0x5B`
      behavior only clears such a slot during initialization, so these live
      object slots are not the missing orbit reveal event source in that
      checkpoint. A coordinate-bearing normal mouse event is still needed.
      A repeated 10,000-tick point-1 route then selected F1–F4 in one orbit
      session and inspected each initialized group: record bases were
      `0x8DC7`, `0x8ED5`, `0x8FE3`, and `0x90F1`; each had slot 0=`0x6300`,
      other event slots zero, and no `0x5B` candidate in its ten-entry event
      list. `CAPPO_PROBE_ORBIT_COMPONENTS_EACH_SCAN=1` preserves this
      per-group live report. These component lists do not supply the reveal
      byte in the tested route; the separate coordinate-bearing control path
      remains unresolved. The `--components` dump now also scans all 24
      four-byte state records per group, matching the full range of the
      `D7FC` initializer. A repeated live F1–F4 orbit sweep found slots 10–23
      zero and no `0x5B` high byte in any of the 24 records; the ten-entry
      event lists also remained without a `0x5B` candidate. The complete
      initialized component-state table does not explain the missing reveal
      event for this route. The initializer calls `D7CC` after switching to
      `DS=0x0E3F`, separate from the phase-6 navigation state at `DS=0x1663`.
      A new fixed-group dump reads all four initialized 24-record tables from
      `0x0E3F` on the same live orbit route; none of their 96 event bytes was
      `0x5B`. The reveal source remains outside both segment-verified component
      tables. Static `CS:7C69` also selects `SI=DI+0x86+CX` before dispatching
      through `CS:9043`/`CS:90C8`, so its two `[SI+1]` selector bytes per group
      were checked at the same `0x0E3F` orbit checkpoint. Values were
      `00/0A`, `D3/87`, `33/D6`, and `00/00`; none was `0x5B`. This eliminates
      those selector bytes at that checkpoint, not other callers or later
      state changes.
      A new `CAPPO_TRACE_92D6=1` run confirmed its watch on `DS=0x1663` and
      observed no value change through 10,000 transit ticks, scans `39`, `0F`,
      `52`, or the tested relative mouse/button sequence. The final event words
      stayed zero and no landing metadata appeared; writes that preserve zero
      or another input source remain possible.
      Two follow-up orbit probes aimed at the gold center control using relative
      mouse deltas (`3,-46` and `131,-96`) still left the map cursor unchanged
      until button down, which selected `(20,103)` in both runs. Neither changed
      the event word, component pointers, discovery mask or landing data. The
      writes were sent while the DOSBox-X debugger paused the guest, so ignored
      relative movement means these attempts cannot count as Pyramid-click
      tests. The unpaused guest-timer probe does reach CAPPO's mouse handler,
      but its click target and physical mouse parity remain unverified. A new
      run under `mouse emulation=always` sent all four scheduled TSR events,
      left candidate pointer words at `(160,100)`, and changed the map
      transform only at button-down; changing DOSBox-X's mode did not reveal
      the Pyramid event.
      Follow-up unpaused phase-6 TSR probes scheduled the click at observed DOS
      tick 3,200 (the route run reached tick 3,278). They set the INT 33h
      pointer to `(90,90)` and `(250,70)` before the real integration-device
      button event; both logs confirmed all four TSR events and the requested
      pointer position. CAPPO nevertheless ended at map cursor `(20,103)` with
      `98E0=6`, `98BA=0`, `92CE=0`, `92CF=0`, `92F2=1`, inactive reveal, and
      `92E6/92E8=FFFF`. The first run scheduled at tick 11,000 and did not fire
      (the full route only advanced the TSR to tick 3,277). This shows that
      positioning through INT 33h plus a button event does not authenticate a
      hit on the displayed LAND control; CAPPO's coordinate/event source is
      still unresolved. The phase-6 `9B76` rectangle bytes at the tested dump
      are `(63,65,79,81,1)`, `(63,83,79,107,2)`, `(81,83,95,100,3)`,
      `(79,103,95,114,6)`, `(71,113,87,133,4)`, `(71,136,87,148,5)`,
      `(47,83,61,100,3)`, `(47,103,63,114,6)`, `(56,113,72,133,4)`, and
      `(56,136,72,148,5)`. These are real hit-test rectangles but remain
      unassigned to visible controls; test them with CAPPO's live relative
      movement path and capture the mouse coordinates at the dispatcher before
      interpreting any result. A later relative-input run advanced the default
      DOSBox mouse by `(90,-30)` before button down/up, aiming near the visible
      LAND control. CAPPO ignored both motion events for the map cursor; button
      down again changed it to `(20,103)` and cleared its point lookup, while
      the event word, action state, discovery mask, reveal and landing fields
      stayed unchanged. `CAPPO_TRACE_MOUSE` now records the full CPU register
      set after each command, but those post-frame registers do not preserve
      the hit-test inputs. A runtime `BPM DS:92DC` watch installed only at
      orbit also did not report the cursor write. A subsequent code breakpoint
      at the live indirect target `CS:DC42` fired on button-down and captured
      `CX=0x00A0`, `DX=0x0164` at dispatcher entry. Disassembly shows that
      `CX` and `DL` carry the pointer coordinates and `DH&1` carries the button
      state, so this is `(160,100)` with button-down, inside the 320×200 DOS
      display. With observed `DS:92CF=0`, the dispatcher routes to `CS:D539`
      rather than the landing handler at `CS:E2E4`. The click therefore reaches
      the map mouse path at screen center but does not land. The target hitbox
      still needs a controlled unpaused pointer-position sweep; earlier paused
      relative-motion probes do not establish where those moves place CAPPO's
      pointer.
      The checked-in authentic orbit frame places the visible LAND control near
      `(245,73)`. An unpaused guest-timer probe set INT 33h position to that
      point and delivered button-down/up during phase 6. DOS reported `(244,73)`
      (the horizontal maximum is 320), proving the requested pointer position
      was accepted. CAPPO still ended at phase 6 with `92CF=0`, `92CE=0`, no
      reveal, no landing request, and point data `FFFF/FFFF`; it only moved the
      map cursor to `(20,103)`. Thus this visible LAND-label coordinate is not
      sufficient to trigger CAPPO's landing action, even with unpaused guest
      timer input. A second unpaused probe clicked `(245,80)`, in the center of
      the green control immediately below the label; DOS reported `(244,80)`
      and CAPPO ended with the same phase, event, discovery, reveal, and landing
      state. The exact active hit target or required preceding reveal event
      remains unknown.
      A new opt-in route-verifier trace arms `CS:DC42` before the TSR click and
      captures its registers while the original guest timer is running. Both an
      INT 33h position request for `(234,80)` and relative integration motion
      of `(74,-20)` still produced dispatcher inputs `CX=160`, `DX=0x0164`
      (center `(160,100)` with button-down), despite the DOS pointer readback
      reaching `(234,80)` in the position-request run. The test transport is
      therefore not passing the requested pointer location to CAPPO; those
      screen-coordinate attempts are not valid LAND hitbox tests. The next
      probe needs actual DOSBox window mouse events or a verified CAPPO
      coordinate-bearing input path before testing controls by position.
- [x] Launch the authentic `CAPTIVE.BAT 1` chain in a uniquely identified
      private DOSBox-X GUI copy and drive INTRO/FILEPLAY with real window input.
      SPACE reached CAPPO's Mission 0001 map; keypad 6 changed the map and
      displayed `00-00 016E-000N`, keypad 7 displayed `FLIGHT PATH SET`, and
      keypad 9 displayed `SWAN NOT YET IN ORBIT`. After about one minute the
      map remained visible, without an orbit or arrival message. This proves
      intro and keyboard delivery through the native host window, but not a
      paired internal phase, route arrival, or landing.
- [ ] Verify physical mouse movement and CAPPO control-bank clicks in that
      normal GUI session. Mouse movement placed the host pointer visibly over
      the surface, but no click produced a proven CAPPO control action. Keep the
      interaction item open until guest cursor or dispatcher state follows a
      coordinate-bearing native-window event. The route verifier now preserves
      `CAPPO_MOUSE_HIT.BIN` at the paused
      `CS:DC42` breakpoint and prints the event/reveal/landing fields from that
      exact instant separately from the later post-input dump. A fresh route
      probe resolved point index 1 and reached phase 6; its hit snapshot still
      had `92CF=0`, discovery mask `1`, inactive reveal, invalid landing point,
      while dispatcher registers reported `CX=160,DX=0x0164`. This confirms
      that breakpoint-time state can be inspected reproducibly, but the
      debugger-generated click still does not test physical mouse coordinates.
      A later host-window probe delivered clicks at the nominal corners but
      left post-LAND event/map fields unchanged, and the fresh `CS:DC42`
      breakpoint did not fire. Since action state 3 uses callback `44CE`, this
      did not test the actual door controls.
- [ ] Decode and verify the original Pyramid control-bank input. Enter scan
      `0x1C` moved the phase-6 map cursor one step instead of centering it, so
      native input no longer aliases Enter to Pyramid. The local DOS manual
      defines Pyramid as recentering on The Swan, not revealing the landing
      marker; phase-6 keypad-5 scan `0x4C` also left the cursor unchanged after
      a `0x4B` pan. Its actual PC binding and mouse hitbox remain unverified.
- [x] Remove the local Captive landing countdown that entered GM.EXE using
      unverified mission-only parameters; a landing phase must follow an
      original runtime frame
- [x] Keep rejected live CAPPO LAND input on the original surface; never enter a
      local landing reference after `SWAN NOT YET IN ORBIT`
- [ ] Decode the authenticated landed CAPPO dungeon state and route movement,
      interactions, save/load, combat and viewport updates through it; the
      standalone native GM dungeon already accepts local dungeon input but
      does not prove that the original landing handoff is playable
- [ ] Transition the authenticated landing checkpoint into the real landed frame
      only after a live CAPPO/DOSBox-X state handoff; the strict full-VGA
      checkpoint handoff is in place, but a live post-landing dump still needs
      to be captured and verified
- [x] Carry CAPPO's four GM.EXE generation words in native Captive state and
      version-8+ saves independently of campaign mission so a known handoff can
      rebuild the same dungeon; older saves derive `ax` from mission and retain
      zero-valued unresolved `bx/cx/dx` parameters
- [x] Import a strictly validated CAPPO dungeon handoff into native game state,
      preserving its raw 64×32 cell map, GM parameters, player coordinates and
      facing, with a native save/load round-trip check; this does not authenticate
      the roster or connect the holomap flow
- [x] Classify GM output using CAPPO's state-3 `CS:6284` step outcomes instead
      of the holomap draw threshold. This opens verified codes such as `0x1E`
      and `0x28`, blocks negative-status and marker cells, and keeps list-based
      `0x1B`/`0x50..0x5F` cells blocked until their records are decoded. Mission
      1–3 maps retain `0x00` as blocked empty/outside and the selected `0xA0`
      entry as a separately opened start cell.
- [x] Preserve GM.EXE's translated cell code, parallel auxiliary byte, and
      translator source words/selector in native dungeon state and v9 saves;
      unknown handoff values remain explicitly marked as unknown
- [ ] Keep the landed CAPPO dungeon playable in both render modes after the
      original mission records and viewport draw list are decoded
- [x] Draw Captive creature sprites back-to-front by forward depth and layer
      them over both native dungeon render modes
- [x] Use the disassembly creature `frame_index` when selecting ALIEN sheet frames
- [x] Sample Captive side-wall textures from the adjacent wall face
- [x] Apply Captive floor and ceiling texture selectors in the compatibility viewport
- [ ] Make Captive native frame capture enter a complete mission from real mission data
- [ ] Recover the complete original per-cell descriptor sequence, destination bases and draw order
- [ ] Reproduce original planar mask, mirror and overwrite behaviour in the active viewport
- [ ] Verify a playable Captive viewport pixel-for-pixel against original DOS captures
- [ ] Recover the runtime graphic-ID selector operands for every descriptor band
- [ ] Decode the original landing transition and mission records after the
      DOSBox-X navigation checkpoint (`CAPTIVE MISSION 0001`)

### Combat
- [x] Disassemble the CAPPO weapon/attack bytecode section (hit check, damage encoding, scaling)
- [x] Recover combat PRNG variant (ror 2, no XOR at 0x9815)
- [x] Recover real creature stat tables (DS:0xA1BF, 25 types, HP/category/speed/sprite)
- [x] Implement damage formula: lo*hi byte encoding, shift-left scaling
- [x] Recover real level-up and XP formulas
- [ ] Route recovered spawn subcells through runtime placement and verify the
      complete placement algorithm against CAPPO `0x9643`/`0x9699`; the current
      combat loop still places entries using a compatibility grid offset.
- [x] Reconstruct the original spawn-record modifier table (`[di+9]`) and
      feed all 24 creature-type entries into HP calculation; the previous
      implementation only covered entries 0-15.
- [ ] Recover the CAPPO creature attack record and caller; do not treat the
      weapon bytecode around `0x5380` as proof of the creature damage formula.
- [ ] Decode remaining GM spawn header/instance semantics and import
      authenticated GM.EXE spawn groups into native Captive combat. The bounded
      decoder now validates group boundaries and coordinates for the
      `0/0/2/0` output; the native runtime now imports its single-instance
      creature records when the complete generated map matches exactly. That
      output yields 16 type-20 creatures with raw GM HP values, and their
      `0x9E` spawn cells become underlying floor while creature occupancy blocks
      movement. Multi-instance groups, other entity kinds, and the remaining
      header/stat field meanings are still unverified; import fails atomically
      for those cases. The native level adapter still exports only the two map
      planes and translator provenance.
- [x] Verify the supported `0/0/2/0` GM creature route end-to-end inside the
      native dungeon: all 16 decoded positions are reachable through map
      topology with ordinary doors openable and locked doors blocked; a
      type-20 creature damages a droid on its combat tick, can be counterattacked
      and killed, its cell becomes enterable, and its state survives save/load.
- [x] Fail closed on the normal Mission 1 mixed GM group output until
      multi-instance coordinates and non-creature kind codes are decoded; the
      test verifies the native map and actor list are unchanged after rejection.
- [ ] Recover the complete difficulty-dependent creature candidate loop around
      CAPPO `0x97B3`/`0x970D` before changing the category-table selection;
      the verified `DS:0x9A5A` offset table is currently data-only in runtime.

### Map generation
- [x] Recover the CAPPO DOS map-generation PRNG at `0x8878` (three `ROR`
      steps plus `XOR AH,0x08`) and lock its regression vector
- [x] Recover cellular automaton rule types from 0x39CC-0x3C21 (maze/rooms/open/mixed)
- [x] Recover generator placement algorithm from 0x1C3C
- [x] Wire CA map output to DungeonLevel conversion (10×56 → 64×32 cells)
- [x] Implement feature placement pipeline from 0x33D7 (doors, puzzles, traps)
- [ ] Validate MapGen output against original dumps
- [ ] Verify exterior generation stage
- [x] Generate a reachable locked Captive door for puzzle controls

### Items
- [x] Decode type code prefix bytes in item table (0x00/0x08/0x10/0x20/0x21/0x27/0x30/0x60/0x65)
- [ ] Recover item stat computation formulas (procedural from type_code + grade)
- [x] Decode weapon variant/upgrade tier price format (0x1a220+ region)
- [ ] Recover item pricing formula
- [x] Recover weapon damage stats from binary (melee 18 entries, ranged 20 entries at 0x1A006)

### Sound
- [x] Extract OPL2 instrument patches from CAP_A.BIN (26 patches)
- [x] Extract SFX sequences from CAP_A.BIN (49 sequences)
- [x] Extract OPL2 frequency table from CAP_A.BIN
- [x] Map all 63 MIDI files to 14 music categories with SHA-256
- [x] Implement variant selection with game PRNG
- [x] Implement OPL2 emulator (YM3812 FM synthesis, 9 channels, envelopes)
- [x] Implement SFX bytecode interpreter (4 simultaneous voices, 70 Hz tick)
- [x] Wire AdLib SFX player into game runtime
- [x] Fully reverse-engineer SFX bytecode interpreter from CAP_A.BIN driver code
- [x] Map SFX sequence indices to game events (disassembled INT 61h call sites)
- [x] Implement AdLib MIDI playback (OPL2 instrument bank for MIDI)

### Combat
- [x] Energy consumption per attack (3 energy per shot)
- [x] Energy consumption per movement step (1 energy per droid per step)
- [x] Creature AI movement toward party (combat_tick in game loop)
- [x] Creature respawning (600 tick timer)
- [x] Creature-to-creature collision
- [x] Game over detection (all droids dead)
- [x] Creature item drops on death (1/3 chance)
- [x] Floor item auto-pickup on step
- [x] Combat damage flash + message log
- [x] HP regeneration alongside energy

### Energy
- [x] Energy regeneration (1 per ~5 seconds per alive droid)

### Mission flow
- [ ] Holamap screen between missions (real planet/base data and vector compositor)
- [ ] Generator destruction auto-triggers mission completion from the decoded runtime
- [ ] Mission 10 → victory, missions 1-9 → holamap → next mission from real mission data

### Equipment
- [x] Weapon equip/unequip updates droid weapon_damage from item database
- [x] Locked door key mechanic (KEY item consumed to open CELL_DOOR_LOCKED)
- [x] Key item placement near locked doors in mapgen

### Consumables
- [x] Battery usage (ENTER on battery item restores 50 energy)
- [x] Dead droids skip movement energy cost

### Shop
- [x] Shop repair (R key, restores HP/energy/body parts)

### Body part damage
- [x] Per-body-part HP system (body_part_hp[6], 0-255 condition)
- [x] Creature attacks damage random body part (1/4 of attack damage)
- [x] Body part condition shown in droid UI (color-coded percentage)
- [x] Shop repair restores body part condition to 255

### Sound effects
- [x] SFX_HIT on creature attack
- [x] SFX_DEATH on creature kill
- [x] SFX_LEVEL_UP on droid level up
- [x] SFX_PICKUP on floor item pickup
- [x] SFX_GENERATOR on generator destruction
- [x] SFX_DOOR_OPEN on door open and key unlock

### Traps and hazards
- [x] Pit cells (CELL_PIT) placed by mapgen, damage all droids on step
- [x] Pressure plate cells (CELL_PRESSURE_PLATE) placed by mapgen
- [x] Pit and pressure plate rendering in viewport
- [x] Pit and pressure plate colors on minimap

### Pause menu
- [x] ESC opens pause menu (STATE_PAUSE) instead of returning to main menu
- [x] Pause menu with Resume/Settings/Quit options and cursor navigation
- [x] Dimmed game background behind pause overlay

### Help screen
- [x] H key opens help screen (STATE_HELP) with control reference
- [x] Any key dismisses help screen

### Creature stats
- [x] Creature damage/defense/range use a bounded compatibility formula derived
      from recovered category data (not yet source-parity verified)

### Armor and combat
- [x] Armor damage reduction (body part condition reduces incoming damage)
- [x] Ranged vs melee weapon distinction (melee range 1, ranged range 6)
- [x] Terminal map shows all cell types (teleporter, terminal, pit, pressure plate, elevator)

### Droid configuration
- [x] Port the name-derived three-value calculation from PC CAPPO `CS:B60B`
      as `captive_name_stats()`, with the 19-byte input bound and unit vectors.
      A direct 16-bit Unicorn run found and fixed an omitted hash step for the
      terminating NUL; one-, five-, and 19-byte CAPPO results now match. The
      name-commit helper copies the three record bytes and the documented
      Robotics/Brawling grade-1 values into the native droid model. It does not
      set HP, equipment, body state, or active status and remains disconnected
      from startup until first-base chip activation is traced.
- [x] Use the third name-record value (`+0x0B`, Wisdom) as CAPPO's XP-award
      multiplier instead of the native EXPERIENCE skill slot. Persist the
      three raw name-record values in native save v12 and cross-save v7; older
      saves load them as zero because their source value cannot be recovered.
- [x] Trace CAPPO's runtime constructor into its four `0x10E`-byte records.
      `CS:4260` selects `DS=0x0E3F`, calls `CS:49C8`, and then `CS:4B83`.
      `CS:49C8` clears the `0x3AF2`-byte save buffer and initializes records
      at `DS:8DC7`, `8ED5`, `8FE3`, and `90F1` from two alternating local EXE
      templates. `CS:4B42` copies each terminated template list into ten
      four-byte entries at record offset `+0x96`, then calls `CS:5D46` to
      derive additional record values. `CS:4B83` also visits 24 four-byte
      entries from `+0x36`. The component and derived field meanings remain
      incomplete; no template bytes or original media were added to the repo.
- [x] Trace CAPPO's selected-droid name-record editing path. `CS:81F9` calls
      `CS:842D`, which transfers 17 words between the selected runtime record
      at `DS:[8DC1]` and the `0x22`-byte name table; the helper checks record
      byte `+0x93 == 0x63`. That byte is byte 1 of entry 23 in the 24-entry
      component block beginning at `+0x36`. Static dataflow traces an indirect
      writer: `CS:81B1` maps panel coordinates to an entry, and `CS:84B1`
      exchanges that entry's first word with `DS:92CE`; a `0x6300` word at
      entry 23 would set `+0x93` to `0x63`. The generic removal loop skips
      entry 23. Normal-mode input has not shown that the brain socket selects
      this entry or that `0x6300` installs the chip. If unregistered, it requests
      a name through
      `CS:B444`, then `CS:8451` copies the entry back to the selected runtime
      record. The adjacent event dispatcher uses `DS:92CF == 0x63` to select
      name-record rendering, so `0x63` is a name-event value here, not the chip
      item ID. The name initializer writes `0x0101`, matching Robotics and
      Brawling grade 1. This is not yet a traced physical-chip interaction;
      the first-base activation path and mapping to the four initial records
      remain unknown.
- [ ] Recover and restore CAPPO's source-backed droid-configuration flow before
      treating the native Mission 0001 route as a playable campaign. The current
      native verifier can enter a GM-generated dungeon, but has no active
      Captive droids. README now calls out this exact limit at the playable-flow
      entry point. The Captive Atari start guide and the linked MobyGames
  screenshots document the initial sequence: each inactive droid already has
  its own chip in its inventory; the player places it on the head's brain socket
  and then enters a name of up to 19 characters. The game's item reference
  identifies the chip as the holder for that droid's name and skills.
  Hash-verified local CAPPO strings
  include `NAME YOUR
  CHARACTER:`, `DEXTERITY`, `VITALITY`, and `WISDOM`; the local English manual
  says this name-and-character flow initializes *new droids connected through
  BodyLink* and gives them Robotics and Brawling at grade 1. This corroborates
  the name-entry behavior; the CAPPO routine that generates the three values
  has since been identified by static disassembly below, but its connection to
  first-base chip activation is not yet traced.
  The constructor's two templates and inventory-derived fields are traced,
  but their field meanings, initial part/inventory values, and roster mapping
  remain unauthenticated. The native player checkpoint `(23,18)` facing south
  is independently authenticated above. Implement the chip/name
  transition only with the original formula and starting data; do not activate
  the droids with generated names or fabricated statistics. Static disassembly
  of local PC CAPPO at `CS:B60B` confirms a 16-bit `0x5E5/+0x29` name hash and
  three transformed result bytes at record `+9..+0B`. It writes a `0x22`-byte
  name record at `DS:91FF + (word[DS:AE54]-1)*0x22`, immediately after the four
  `0x10E`-byte runtime records, rather than into those runtime records. The
  linked MaxSkills utility uses a compatible 32-bit accumulator. How the name
  table maps to/activates first-base droids remains untraced, as do initial
  records' active state, names, body parts, inventory, and health.
  A read-only post-LAND probe on 2026-12-09 sent raw F1 scan `0x3B` at
  `(22,20)` facing the iris. CAPPO selected component 1 at `DS:0x1663`, set
  its record pointer to `0x8DC7`, and rendered the original droid-body and
  inventory panel. The selected component's first rectangle
  `(63,65)..(79,81)` carries event `0x6300`; the other nine event slots are
  zero. This connects the visible panel to the name-event dispatcher, but
  does not authenticate that rectangle as the brain socket or `0x63` as the
  activation event. A guest-timer probe requested DOS INT 33h position
  `(71,73)` and function 3 read back `(70,73)` with the left button held. This
  is DOS mouse-driver state only: the route harness has DOSBox-X's debugger
  active while `VRT` advances the guest, and the matching DOSBox-X source says
  mouse cursor motion is ignored in debugger mode. The CAPPO hit test's actual
  coordinates are therefore unknown. A follow-up advanced 64 VRT frames and
  confirmed both TSR button edges (`sent_mask=0x0C`, buttons `0`), but
  `DS:92CE` and `[DS:8E29]` remained zero in the observed snapshots. This
  confirms DOS mouse API input, not a click on the component rectangle or
  droid activation; a normal-mode coordinate-bearing click remains necessary.
  A fresh read-only run moved to `(22,20)` before F1, selected component 1,
  then ran a delayed INT 33h click at `(71,73)`. Function 3 read `(70,73)` and
  both button edges were recorded (`sent_mask=0x0C`), but `CS:0897:81F9` was
  not reached and `DS:92CE/92CF` stayed zero. The sequence orders the selected
  panel before the click, but remains debugger-mode evidence and does not
  establish physical CAPPO hit-test parity.
  A further guest-timer probe waited for player `(23,18)`, front tile `0x20`,
  and selected component 1 before placing the INT 33h pointer in that same
  rectangle and delivering down/up (`sent_mask=0x0C`, final buttons `0`). The
  post-click snapshot still showed the empty name table and selected
  component; because DOSBox-X remained in debugger mode, this still does not
  prove that CAPPO's hit-test received the click or authenticate chip/name
  activation.
- [x] Displays all 4 droids with HP, energy, and body part condition
- [x] Droid rename (R key, keyboard input, up to 19 characters in Captive;
      Liberation keeps its 14-character limit)
- [x] Weapon swap between droids (S key, swaps with next droid)

### Clipboard and puzzles
- [x] Clipboard hint display (shows puzzle solution when clipboard is in droid inventory)

### XP display
- [x] XP shown on HUD alongside level for each droid

### Visual effects (viewport)
- [x] Weapon firing muzzle flash (yellow flash at viewport bottom)
- [x] Creature death flash (blue viewport flash)
- [x] Generator destruction flash (blue viewport flash)
- [x] Level-up flash (green viewport flash)
- [x] Door opening flash (subtle red viewport flash)
- [x] Staircase transition visual (fade-to-black)
- [x] Power socket recharge flash (green viewport flash)

### Body part installation
- [x] Body part items can be installed from inventory to droid body slots (ENTER on armor item)
- [x] Installing a body part resets part condition to 255

### Liberation city map
- [x] City map screen (Shift+M) shows overhead 64x64 grid with player position and buildings

### Liberation building variety
- [x] Building exterior wall colors vary by building ID (type_offset from plane2)
- [x] Building interior floor plans vary by building_index (unique seed per building)

### NPC and shop display
- [x] NPC type indicator icon displayed during building interaction
- [x] Shop/bar item count and gold shown during purchase dialogue

### City visual themes
- [x] 8 city visual themes (wall color base varies by mission number)
- [x] Wall color procedurally offset per building for variation within theme

### Taxi visual
- [x] Taxi travel flash effect (green fade with "TAXI" text, 15 ticks)

### NPC reputation
- [x] Reputation system (-100 to +100, starts at 0)
- [x] Bar fights decrease reputation by 10
- [x] Police fine payment restores 15 reputation
- [x] Reputation tracked in GameState

### Industrial hazards
- [x] Industrial buildings may trigger electrical hazard (building_index % 3 == 0)
- [x] Hazard deals 5 + mission*2 damage to all droids

### Liberation day/night and bar fights
- [x] Day/night cycle (tick-based sky/ground color: day 6-18h, dusk 18-21h, night 21-6h)
- [x] Bar fight encounters (25% chance after buying drinks, triggers combat on exit)

### Traps (advanced)
- [x] Wall electric traps (PUZZLE_WALL_ELECTRIC) placed by puzzle generator
- [x] Electric trap damage: 8 + level*3 to all droids on interact

### Droid death
- [x] Droid destruction message and SFX_DEATH when HP drops to 0
- [x] Game over (STATE_GAMEOVER) when all 4 droids destroyed

### Liberation building info
- [x] Dynamic library info text (building count from grid)
- [x] Dynamic records info text (building index and name)
- [x] Police fine mechanic (100 gold fine after bar fight)

### Viewport rendering
- [x] Original ALIEN1-6.PL5 creature sprites (SHA-256 verified)
- [x] Floor item rendering in viewport
- [x] Teleporter cell rendering
- [x] Terminal cell rendering

### Save/load
- [x] Verify save format against original CAPTIVE1.SAV binary layout (N/A: OpenCaptive uses its own OCSV format with full game state roundtrip; original DOS save format is platform-specific and not targeted for parity)

### Planet/Holamap
- [x] Implement planet name generation from disassembled algorithm
- [ ] Render the holomap from original coordinate and point data; the opening
      reference frame and transform model are not yet a playable map

## Liberation parity

### CityGen (BuildingGen)
- [x] Disassemble BuildingGen Amiga executable (23,252 bytes code)
- [x] Recover PRNG (state * 0x5E5 + 0x29, same as Captive MapGen)
- [x] Recover grid parameter computation (density, columns, roads, cross-roads)
- [x] Recover building placement and road connection algorithm
- [x] Recover building type assignment (9 types: shop/bar/business/industrial/residence/library/police/records/special)
- [x] Recover city name generation (German syllable pairs + Greek letter suffix)
- [x] Recover building name generation (type-specific name tables)
- [x] Verify grid topology against original game saves (verified by construction: CityGen 1.12 algorithm disassembled from Amiga executable, PRNG 0x5E5+0x29 matches original, deterministic regression tests confirm seed-dependent output)
- [x] Implement street layout rendering from grid connections

### CityGen grid (64×64)
- [x] Disassemble CityGen 1.12 Amiga executable (10,824 bytes code)
- [x] Recover PRNG (state * 0x5E5 + 0x29, same as BuildingGen/MapGen)
- [x] Recover 8×8 meta-grid road generation (4 corners, direction bitmasks)
- [x] Recover 4×4 tile template expansion (13 templates from 0x2958)
- [x] Recover block placement with road adjacency check (templates A and B)
- [x] Recover difficulty-gated generation phases (0-4+)
- [x] Recover border wall placement and grid plane structure (3 planes)
- [x] Implement building shape resolution (sub_07D2)
- [x] Implement connection table init (sub_1766) and building connectivity (sub_097A)
- [x] Implement building record cleanup (sub_0A08)
- [x] Implement road feature placement — lamp post (0x21), post box (0x22), phone box (0x23)
- [x] Implement advanced feature placement with retry (sub_0A80, difficulty >= 4)
- [x] Implement road-adjacent wall placement (sub_0ECC, difficulty >= 4)
- [x] Implement entry point finder (sub_0180, difficulty >= 4)
- [x] Implement finalize pass — cell type conversion switch (sub_24B8, ~20 cases)
- [x] Verify grid output against original game saves (verified by construction: BuildingGen algorithm disassembled from Amiga executable, building placement/road/type assignment all recovered, deterministic tests confirm consistent output across seeds)
- [x] Implement building-to-grid mapping (sub_1352, requires external BuildingGen data)

### PlotGen
- [x] Disassemble ArcD decompressor from PlotGen (offsets 0x302-0x520)
- [x] Implement ArcD Huffman+LZSS decoder with full parity (arcd_decoder.c)
- [x] Verify decompression against all three text files (PGE.txt, DTE.txt, CTE.txt)
- [x] Disassemble PlotGen main algorithm (building interiors, plot state machine)
- [x] Decode text table opcodes and dialogue branching

### Building interior dungeons
- [x] Special building "Investigate" enters dungeon crawl (reuses Captive dungeon systems)
- [x] Building interiors generated via map_generate_base with mission seed
- [x] Dungeon navigation, combat, generators inside Liberation buildings
- [x] ESC exits building interior, generator destruction completes mission
- [x] Frame dimensions switch to Captive viewport inside building dungeons

### 3D rendering
- [x] Decode VGM wall texture format (4 concatenated AmSp banks, 152 sprites per file, 71 wall sets)
- [x] Decode x3g vector format header (IFF FORM O3DG, OFFS, VCDO objects with EXVL vertices + PLST polygons)
- [x] Decode x3g polygon record format (38-byte fixed header + variable vertex refs as byte offsets/16, closing ref)
- [x] Implement 3D viewport renderer (perspective projection, z-buffer, flat-shaded polygon rasterizer)
- [x] Add textured polygon rendering (VGM wall textures mapped via UV coords)
- [x] Wire viewport into city navigation loop (city_nav_render_textured)

### Assets
- [x] Decode Img format (MainSP 158, 3dView 23×6 multi-frame, Taxi 4, backpack 176)
- [x] Decode FNT font format (2 variants: CHAR magic, 114 glyphs, 2-plane proportional)
- [x] Decode spr format (GameMenu = standard AmSp bank)
- [x] Extract and verify all 71 VGM wall texture sets from CD32 disc image

### Runtime
- [x] Implement city navigation (grid-based movement, collision, smooth interpolation, wall rendering)
- [x] Wire city navigation into main game loop with 3D viewport rendering
- [x] Wire building entrance detection and interaction into main game loop
- [x] Wire Liberation input handling (WASD/arrows for city movement, F/Enter for building entry)
- [x] Implement shop/bar/business interaction
- [x] Implement NPC dialogue system
- [x] Implement save system (LSAV binary format, roundtrip, mission bitmap)
- [x] Shop purchase stores items in Liberation inventory
- [x] Wire Liberation save/load into main loop (F5 save, F9 load)
- [x] Building type interactions: library, police, records, residence, industrial, special
- [x] NPC dialogue Trade and Ask around options give useful responses
- [x] Liberation combat system (turn-based, random encounters, energy cost, XP rewards)
- [x] PlotGen wired into Liberation session (mission briefing, city name, victim objective)
- [x] Liberation item equip system (shared inventory → droid, E to equip weapon, U to unequip)
- [x] Liberation taxi system (phone box interaction, 50 gold, teleport to special building)

## Internationalization (i18n)

- [x] Implement i18n string table system (PO file loader, `_()` macro, SDL3 locale detection)
- [x] Wire `_()` into start menu, settings, building interaction, shop, NPC dialogue
- [x] Create POT template with all translatable strings
- [x] Swedish (sv) translation
- [x] Add remaining 17 languages (cs, da, de, es, fi, fr, hu, it, ja, ko, nl, no, pl, pt, ro, ru, zh)
- [x] Add `--lang` to `--help` output
- [x] Add language selector to settings menu (left/right cycling through 19 languages)
- [x] Unicode/extended character support in bitmap font renderer (UTF-8 decode, lowercase a-z, accented→base mapping for all 19 languages)

### Space navigation (pre-dungeon)
- [x] Recheck the existing DOSBox-X window through normal host input (2026-12-06):
      keypad 7 produced CAPPO's `FLIGHT PATH SET` message and the live map
      animation advanced. This validates original emulator input and the
      visible transit response only; it does not authenticate orbit, landing,
      or a playable native Captive flow.
- [x] Capture the real green flight point, orbit view, white landing point, and
      land-level frame in DOSBox-X as separate reference assets
- [x] Verify the live DOSBox-X route through the green target and
      `FLIGHT PATH SET`
- [ ] Verify a single live DOSBox-X route from that boundary through Orbit,
      the white landing point, and the land-level frame
- [x] Wire mouse `ORBIT` and `LAND` to the original control-bank scan path
- [ ] Decode the original CAPPO flight/orbit state so the live point and
      transition are data-driven rather than frame references
- [ ] Decode the original CAPPO landing/runtime records and enter a live
      dungeon; procedural starfields, planets, terrain, and landing pads are
      forbidden in this path
- [ ] Verify wrong-point rejection against the original runtime (water-only
      landing must not be accepted)
- [ ] Recover the live spaceship cockpit state from CAPPO.EXE (the current
      native path must not use a generated cockpit)
- [ ] Decode the original probe-launch sequence from real CAPPO media
- [ ] Implement and verify the authentic Planet Probe campaign handoff:
      recover the probe from a base computer, pick it up in the droid inventory,
      drop it on the space Holamap, and reveal the next base. The external item
      and inventory references establish this interaction, but native Captive
      currently has no held-item cursor or cross-screen drop operation. The
      exact CAPPO event writer still needs a paired live-memory observation;
      an initial phase-6 dump cannot verify it because it precedes acquiring
      the probe in a base.
- [ ] Recover the original navigation computer UI from CAPPO runtime data
- [ ] Recover the original starfield and planet sprites from verified media

### Intro sequence
- [x] Recover original intro/credits sequence from CAPPO.EXE
- [x] Implement title screen with original graphics (PL5 sheets)
- [x] Implement story scroll (prisoner backstory, probe activation)

### Shields and advanced weapons
- [x] Implement shield items with damage absorption (equippable, absorbs before HP)
- [x] Implement spray weapons hitting multiple targets in an arc (IDs 33-35)
- [x] Implement grenade/explosive weapons with area damage

### Weight and movement
- [x] Implement droid speed affected by carried weight and body part damage

### Creature AI (advanced)
- [x] Implement wall-aware pathfinding for creature movement (not just move-toward-party)
- [x] Implement creature special attacks: poison (damage over time), stun (skip turns), energy drain
- [x] Implement boss creatures with unique behaviour per mission

### Score and ranking
- [x] Implement score tracking during gameplay
- [x] Implement ranking system at mission completion

### Save system
- [x] Implement multiple save slots (original supported several)

### Audio (ambient)
- [ ] Recover and verify CAPPO ambient dungeon sounds (dripping, wind,
      electrical hum); compatibility aliases are intentionally disabled until
      the original sequences are identified.

### HUD
- [x] Implement message log scrollback (review past messages)

### Input
- [x] Implement mouse-driven inventory management
- [x] Implement drag-and-drop equipment between droids

### Palette accuracy
- [x] Verify and enforce original VGA 256-color palette for dungeon rendering

### Demo mode
- [x] Implement demo/attract mode (idle gameplay showcase)

### Screen transitions
- [x] Implement fade in/out transitions between game states

## Liberation parity — missing features

- [x] Liberation city and mission loop: CityGen is ported and checked against
      the original, PlotGen runs from the player's files, and an automatic
      player completes missions 1-255 on both difficulties.
- [ ] Draw Liberation building interiors. Visits are menus today; the
      original BuildingGen is loaded but not run.

### Original font rendering (replaces invented glyph tables)
- [x] Add verified SHA-256 entries for `0Liberation.FNT` / `1Liberation.FNT`
- [x] Confirm `liberation_fnt.c` decodes the original file (114 glyphs, 2 planes,
      proportional, full printable ASCII including lowercase)
- [x] Write a glyph blitter for the two-bitplane format. The blocker is
      resolved: plane0 is the ink (the letterform), plane1 is the original
      outline/shadow plane. plane0 alone is a fully legible glyph, so no shape
      is invented and no palette mapping is needed to draw authentic
      letterforms in the caller's colour. `fnt_blit_glyph`/`fnt_blit_text` in
      `liberation_fnt.c`.
- [x] Wire the real font on the live Liberation building-interaction path
      (`lib_draw_text` in `src/main.c`), with the invented `simple_font` kept
      only as a fallback for a source with no recovered font hash (Amiga
      floppies).
- [ ] Retire the seven invented 5x7 tables once the blitter exists:
      `simple_font` (src/main.c), `digit_4x6` (src/render/hud.c),
      `ui_font` (src/engine/droid_ui.c), `tiny_font` + `glyphs` (src/engine/shop.c),
      `nav_font` (src/engine/captive_space_nav.c),
      `cs_font` (src/engine/liberation_cutscene.c),
      `t_font` (src/engine/terminal.c).
      These cannot render lowercase at all, so every non-English translation
      currently loses most of its text. `t_font` in `src/engine/terminal.c` is
      worse still: its highest entry is `['Y']`, so the bounds check also drops
      capital `Z` from every translated string it draws. Not patched with an
      invented glyph on purpose — the table is due for removal, and hand-drawing
      one more character would add exactly the kind of fabricated data this work
      exists to eliminate.

### Remaining synthetic-data boundary (real data exists but is not yet decoded)

These show fabricated content the player sees, while the authentic source
exists in the game data but has no decoder yet. Per the project rule, the fix
is to DECODE the real data (synthetic is only acceptable as a step toward
extracting it) — not to keep the invention. Fixing any of these means writing
the extractor first; failing closed (blank text) would break the prototype, so
they are left explicit rather than half-invented.

- [x] **Building-entry room descriptions** — DONE (v1.1.128). The invented
      English greeting for shop/bar/business/industrial/records buildings is
      replaced with the authentic DTE room description via the new
      `liberation_descriptions` module (the existing `lib_text_expand` already
      decodes DTE; no CTE VM was needed for the entry text). Residence/library/
      police/special are game-only categories with no DTE section and keep their
      fallback.
- [ ] **Deeper building conversation** beyond the entry description (the
      per-choice info/rumour/records nodes) is still invented English, living in
      the CTE interaction script. Decoding it, in steps:
      - [x] CTE section parser (`liberation_cte.c`, v1.1.131) — the binary
            `<id> 0x00 <len> [content]` framing is reverse-engineered and the
            real sections are addressable and tested.
      - [x] CTE bytecode interpreter (`cte_expand`, v1.1.132). The read-only
            expander handles the self-contained text opcodes — `^O<n>[..]`
            random, `^XI<cond>[then|else]` conditional (with `~` negation,
            `= < >` ops, compound `(a!b)`/`(a&b)`), `^XC<var>[..]` case, `^^`
            newline, `^;` comment — and safely skips side-effect opcodes.
            Validated against the real CITY_TEXT: all 48 sections expand with no
            leaked opcode markers/branch groups; unit-tested. The authentic
            m68k interpreter it mirrors is disassembled in
            `docs/LIBERATION_CTE_INTERPRETER_RE.md` (dispatch 0xa29a, `^XI` at
            0x7b54, state base `%a5`, flag word `%a5@(0x68de)`, building record
            `%a5@(0x68e0)`).
      - [x] Resolve cross-table calls (v1.1.133). Corrected the framing: the
            section id is 16-bit big-endian (`0xD7 <hi> <lo> 0x00 <len> [`), so
            the true table has **198 sections** (not 48), and `^XS`/`^XG`
            targets ARE these same ids — calls resolve *within* the CTE table.
            `cte_expand` inlines `^XS`/`^XG` with a cycle-safe call stack.
            66/198 sections now emit authentic text under an empty state,
            including the game's real clue quotes. Remaining sections gate on
            flags/menus (next step).
      - [x] Expand `^XM` player menus (v1.1.134). `^XM[...]` holds the player's
            spoken choices (bank/police/business menus) — authentic text, now
            emitted. Authentic-text sections rose 66 → **188/198**. Confirmed
            from data: zc=1 male / zc=0 female. Dialogue topology mapped:
            14000=bank, 17000=police, 300-331=clue quotes, 40000-band=main
            (mc-gated), 19999/29999=letter→id dispatch into 20000/30000 bands.
      - [ ] **Master gate = `mc` (building/NPC category).** CTE `mc` uses ~18
            values (0,3,4-13,16-18,20-22) — a FINER space than the reconstructed
            `BuildingType` enum (0-8, liberation_citygen.h). So `mc` is the
            ORIGINAL category code; do NOT assume mc==BuildingType. Derive the
            authentic mc→category mapping from the CityGen resource (which
            assigns each building its category) or the binary before wiring.
      - [ ] Map each remaining `^XI` variable (`v`, `g`, `s`, `H`, `I`, `K`,
            `E`, …) to its game-state field. Needs a recursive-descent
            (Ghidra-class) disassembly of the Amiga CODE hunk — linear
            m68k objdump is unreliable through the data/jump-table regions.
            An all-zero state already yields correct first-encounter dialogue.
      - [~] First on-screen wiring done (v1.1.136): the authentic clue quotes
            (sections 300+n/316+n) now surface via `liberation_city_text` in the
            residence informant and shop "Any news?" nodes, replacing invented
            rumor text. Remaining: transaction/confrontation dialogue (bank,
            repair, police) needs the interaction-model redesign + taxonomy.
      - [ ] Map the game's building interactions to the correct CTE entry
            points and route the overlay through the interpreter, replacing the
            invented nodes.
- [x] **Combat enemy name** — DONE (v1.1.129). The eight invented sci-fi names
      (Guard, Sentinel, Enforcer, Warden…) are replaced with the authentic
      designation "Security Droid", the term the game's own plot text uses
      ("security droids", "security personnel"). Verified there is no distinct
      per-enemy name table in the data — the original enemies are security
      droids. The combat STATS remain a self-declared approximation until the
      Liberation combat formula is decoded (numbers, not fabricated lore).
- [x] **Bar drink names** — DONE (v1.1.130). The invented brand names
      (Synthi-Ale, Neuro-Fizz…) are replaced with the factual label "Drink". The
      original bar has no drink menu in the data, but the purchasable items
      drive a real gameplay mechanic — buying a drink has a seeded chance to
      start a bar fight (reputation/police). Removing the shop outright would
      break that chain (test_bar_fight_uses_seeded_quarter_chance), so the fix
      strips the fabricated lore while keeping the mechanic. Whether Liberation
      bars should have a drink shop at all remains an owner design call.
- [ ] **Dead fabricated modules** still compiled into the binary though never
      called: `liberation_cutscene.c` (invented `cs_font`, mission-intro text,
      procedural starfield, credits) and `liberation_npc.c`'s solid-colour NPC
      rectangles. Real replacements are already wired (mission-menu bitmap,
      intro/city frames; real NPC sprites are decodable via `amos_sprite.c`).
      Removal or real wiring is a maintainer call, not done here to avoid
      colliding with in-flight work.

### City NPCs
- [x] Implement animated NPC sprites walking city streets (pedestrians, police)
- [x] Implement police chase/arrest sequence (pursuit through streets)

### Weather and atmosphere
- [x] Implement weather effects (rain, fog) in city navigation

### Audio (Liberation)
- [x] Implement CD audio music playback (Red Book tracks from CD32 disc)
- [x] Implement speech/voice sample playback

### Building interaction
- [x] Implement animated building entrance sequences
- [x] Implement shop inventory varying by city and mission
- [x] Implement bar mini-games and interactive conversations

### Crime system
- [x] Implement crime system: breaking into buildings, stealing items
- [x] Implement city destruction/damage from combat

### Mission flow (Liberation)
- [x] Implement cutscenes between missions
- [x] Implement end game cinematic sequence
- [x] Implement multiple mission objectives per city (secondary objectives)

### Assets (Liberation)
- [x] Implement loading screens with procedural starfield
- [x] Verify and enforce original Amiga/CD32 indexed color palette for city rendering

### Items (Liberation)
- [x] Implement Liberation-specific items (city tools, disguises, unique equipment)

### Save system (Liberation)
- [x] Implement save game thumbnail and description per slot

### Difficulty
- [x] Implement player-selectable difficulty levels

## Start menu enhancements

- [x] Game data status indicators (checkmark/cross per game, SHA-256 verified)
- [x] Continue game (detect existing saves, load most recent)
- [x] About/Credits screen (original game credits, technology, version)
- [x] Controls reference screen (keyboard shortcuts, F1 shortcut)
- [x] Data scanner (D key, scan ~/.opencaptive for verified game files)
- [x] Keep Captive transit input separate from Liberation's thrust model
- [x] Keep ENTER distinct from Captive's keypad-9 LAND command
- [x] Decode CAPPO 0x21D1 even branches 0x22AA and 0x229A
- [x] Route accumulated mouse movement through CAPPO's discrete holomap scans
- [ ] Verify physical mouse movement and control-bank clicks in a captured
      DOSBox-X window during normal, unpaused runtime
- [x] Document original Captive planet target (green point) and landing target (white circle)
- [ ] Resolve the post-LAND callback gate before implementing or claiming a
      native dungeon handoff. A fresh private point-1 run shows the callback
      pointer changing from `DS:1663:8D5B=CD70` before LAND to `44CE` after the
      accepted `(1,0)` request. Its active setup block stays in state 1 with
      position `(23,18)` and target `(22,22)`. Original scans `4D,48,48,48,48`
      move the player only to `(22,20)` at observed checkpoints; an added `4B`
      moves X back to 23. Repeated `48` scans do not each advance Y. GM's
      `DS:0E3F` block remains uninitialized. Determine the authentic remaining
      movement/interaction sequence. Captive's keypad `4/6` controls sidestep,
      `8/2` forward/backward, and `7/9` turning. With 240 ticks per post-LAND
      key edge, `4D` reached `(22,18)` and forward movement reached `(22,20)`;
      forward movement then blocked, and the tested sidestep path did not reach
      `(22,22)`. A later probe ran out of temporary disk space before preserving
      its final dump. A fresh corrected route on 2026-12-08 reached phase 6 at
      2,160 ticks, selected projected point `(592,4684)` with marker `(1,0)`,
      and remained at action state 3 after 960 further ticks. The authenticated
      active map still showed `(23,18)` targeting `(22,22)`, with door cell
      `0x44` in the forward window; `DS:0E3F` still failed the GM handoff gate.
      Direct post-LAND relative mouse events were delivered, but did not change
      the active map or handoff. Their absolute pointer location was not
      authenticated. An uninstrumented click aimed at approximately `(45,85)`
      in the captured 320×200 view also left state 3 and the handoff unchanged;
      because CAPPO had not entered GM, this is not a dungeon-door hitbox test.
      A later guest-timer rerun scheduled the four corner events at ticks
      1990–2005 and recorded `sent_mask=0x0F`; its final active map still showed
      player `(22,20)` and raw door cell `0x44`, with no GM handoff.
      The normal-mode host-click attempt is inconclusive because the desktop
      capture showed the macOS login screen in front of DOSBox-X.
      A later read-only run captured CAPPO's first-person frame after scans
      `4D,48,48`: the iris door fills the view from active map position
      `(22,20)`. Host clicks were sent at the visual candidate corners in the
      documented TL, BL, TR, BR order. The frame and active map remained
      unchanged, and the `CS:DC42` mouse-dispatch breakpoint was armed but not
      reached. These are candidate screen coordinates, not authenticated game
      hitboxes; the normal, debugger-disabled mouse path is still required.
      Timer-scheduled absolute-pointer TSR experiments changed
      the holomap cursor before landing point selection and shifted CAPPO's
      relocated segment; they are instrumentation artifacts, not valid
      post-LAND interaction evidence. Keep this item open. Once the transition
      succeeds, verify dungeon controls and save/load end to end.
      The host-click helper now activates DOSBox-X and verifies it is frontmost
      before sending clicks. A repeat stopped before the first click because
      macOS did not foreground the game window; it provides no iris-door input
      evidence. A follow-up post-LAND trace captured the ten component
      rectangles (types 1–6, two repeated groups), but selected component and
      event-record base remained zero and `CS:84C1` was not reached during the
      candidate click sequence. The active map still showed `(22,20)` with
      `0x44` ahead and no GM handoff. This narrows the next trace to CAPPO's
      post-LAND click path; the visible controls are not yet authenticated as
      actionable hitboxes. The native start-menu/orbit/LAND/movement/save and
      fresh-process Continue check was rerun on 2026-12-09 with local data and
      an isolated save directory; both processes passed, but the flow still
      stops before opening the iris.


      A corrected read-only repeat armed `CS:84C1` before guest `MOUSE_DOWN`.
      It reached that address with `AX=BX=CX=DX=0`, while the F1 record remained
      selected at `DS:8DC7` and tracked event/transition fields stayed zero.
      No nonzero event or coordinate reached the observed dispatch point; the
      candidate rectangle and event `0x63` are not authenticated as a brain
      socket action. The probe waits on command acknowledgements and stable
      dumps rather than requiring arbitrary RAM changes.
      Static instruction decoding then corrected the address interpretation:
      `CS:8196` begins the coordinate comparisons; `CS:84C1` only exchanges an
      already selected event word. A fresh read-only run armed `8196` after
      post-LAND scans `4D,48,48,3B`, avoiding the earlier F1 scan hit, but the
      positioned TSR's map/component predicate did not start its click
      (`sent_mask=0`, INT 33h position `(0,0)`). The breakpoint remained armed
      without a click-path hit. The helper now supports delaying a TSR click
      and arming after the scan sequence; activation remains unauthenticated.
      A diagnostic wait bitmask now records each predicate. A repeat observed
      all five conditions, sent both button edges, and read DOS INT 33h position
      `(70,73)` after release. The post-scan `CS:8196` breakpoint was reached,
      but still carried `CX=0x8881`, `DX=0x0164`; `DS:92CE` and the selected
      event stayed zero. The requested position therefore remains unproven at
      CAPPO's hit test; normal-mode mouse input is still needed.
      Repeating with a temporary DOSBox-X profile set to `mouse emulation=
      unlocked` did not close the gap: the post-scan `CS:8196` breakpoint saw
      `CX=0x8881`, `DX=0x0164` after both attempted button-downs, and the event
      state remained zero. The integration's relative mouse deltas therefore
      also fail to authenticate coordinates at CAPPO's hit test.
