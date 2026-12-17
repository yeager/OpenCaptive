#!/usr/bin/env python3
"""Read CAPPO's original navigation phase from a DOSBox-X memory dump."""

from pathlib import Path
import json
import os
import struct
import sys


DOS_MEMORY_SIZE = 0x100000
NAVIGATION_DS = int(os.environ.get("CAPPO_NAVIGATION_DS", "1663"), 16)
DGROUP_DS = int(os.environ.get("CAPPO_DGROUP_DS", "0E3F"), 16)
PHASE_OFFSET = 0x98E0
ACTION_STATE_OFFSET = 0x98BA
CURSOR_X_OFFSET = 0x92DC
CURSOR_Y_OFFSET = 0x92DE
MARKER_TYPE_OFFSET = 0x92E6
MARKER_FLAGS_OFFSET = 0x92E8
MAP_SCALE_OFFSET = 0x92DA
LOOKUP_INDEX_OFFSET = 0x92E4
POINT_INDEX_OFFSET = 0x98DE
STATE_92CF_OFFSET = 0x92CF
STATE_92CE_OFFSET = 0x92CE
STATE_92C4_OFFSET = 0x92C4
STATE_92C5_OFFSET = 0x92C5
STATE_92D6_OFFSET = 0x92D6
STATE_92D8_OFFSET = 0x92D8
STATE_92EA_OFFSET = 0x92EA
STATE_92EC_OFFSET = 0x92EC
STATE_92E0_OFFSET = 0x92E0
DISCOVERY_MASK_OFFSET = 0x92F2
REVEAL_ACTIVE_OFFSET = 0x98F0
REVEAL_TYPE_OFFSET = 0x98F2
LANDING_MARKER_TYPE_OFFSET = 0x98B6
LANDING_MARKER_FLAGS_OFFSET = 0x98B8
STATE_5E8C_OFFSET = 0x5E8C
STATE_5E95_OFFSET = 0x5E95
POSITION_CANDIDATES_OFFSET = 0x601D
STATE_931E_OFFSET = 0x931E
ENTER_DISPATCH_OFFSET = 0x8D55
ZOOM_IN_DISPATCH_OFFSET = 0x8D57
LAND_DISPATCH_OFFSET = 0x8D4F
FRAME_CALLBACK_OFFSET = 0x8D5B
FRAME_SETUP_STATE_OFFSET = 0x8CFD
FRAME_SETUP_POSITION_OFFSET = 0x5E80
FRAME_SETUP_TARGET_OFFSET = 0x8CF5
SELECTED_COMPONENT_OFFSET = 0x8DB7
COMPONENT_BASE_OFFSET = 0x8DC1
SHIP_X_HIGH_OFFSET = 0x98C6
SHIP_X_LOW_OFFSET = 0x98C8
SHIP_Y_HIGH_OFFSET = 0x98CA
SHIP_Y_LOW_OFFSET = 0x98CC
CURRENT_DIRECTION_OFFSET = 0x98CE
TARGET_DIRECTION_OFFSET = 0x98D0
TARGET_X_OFFSET = 0x98D2
TARGET_Y_OFFSET = 0x98D4
VECTOR_X_HIGH_OFFSET = 0x98E2
VECTOR_X_LOW_OFFSET = 0x98E4
VECTOR_Y_HIGH_OFFSET = 0x98E6
VECTOR_Y_LOW_OFFSET = 0x98E8
TRANSIT_REMAINING_OFFSET = 0x98EA
TRANSIT_STEP_COUNT_OFFSET = 0x98EC
TRANSIT_STEP_DELAY_OFFSET = 0x98EE


def main() -> int:
    compact = "--compact" in sys.argv[1:]
    return_state = "--return-state" in sys.argv[1:]
    if return_state:
        sys.argv.remove("--return-state")
    if compact:
        sys.argv.remove("--compact")
    if compact and return_state:
        print("Choose either --compact or --return-state", file=sys.stderr)
        return 2
    if len(sys.argv) not in (2, 3):
        print(f"usage: {sys.argv[0]} [--compact | --return-state] MEMDUMP.BIN [EXPECTED_PHASE]",
              file=sys.stderr)
        return 2
    if return_state and len(sys.argv) != 2:
        print("--return-state does not accept EXPECTED_PHASE", file=sys.stderr)
        return 2
    memory = Path(sys.argv[1]).read_bytes()
    if len(memory) != DOS_MEMORY_SIZE:
        print("CAPPO dump must be exactly 1048576 bytes", file=sys.stderr)
        return 2

    if return_state:
        # The active navigation segment and the dungeon DGROUP can differ.
        # Report each independently so a post-LAND capture cannot silently
        # substitute navigation words for the dungeon's return state.
        if any(segment < 0 or segment * 16 + 0x9322 > len(memory)
               for segment in (NAVIGATION_DS, DGROUP_DS)):
            print("Return-state segment is outside the dump", file=sys.stderr)
            return 2

        def read_return_state(segment):
            base = segment * 16
            words = {"phase": 0x8CFD, "return_phase": 0x931E, "context": 0x8D75,
                     "selector": 0x9320, "counter": 0x92F4, "point": 0x92E4,
                     "marked_count": 0x92F0, "seed": 0x92E0, "result": 0x92F6,
                     "route_aux": 0x92E2, "pending": 0x92EA, "target_x": 0x5E7E,
                     "player_x": 0x5E80, "player_y": 0x5E82,
                     "interaction_position": 0x5E95, "landing_record_a": 0x601D,
                     "landing_record_b": 0x601F, "event": 0x92D6, "event_aux": 0x92D8}
            values = {name: struct.unpack_from("<H", memory, base + offset)[0]
                      for name, offset in words.items()}
            values.update(dirty=memory[base + 0x9297], facing=memory[base + 0x5E84])
            values["landing_gate"] = (values["return_phase"] <= 1 and
                values["interaction_position"] in
                (values["landing_record_a"], values["landing_record_b"]))
            return values

        print(json.dumps({"navigation_ds": NAVIGATION_DS,
                          "navigation": read_return_state(NAVIGATION_DS),
                          "dgroup_ds": DGROUP_DS,
                          "dgroup": read_return_state(DGROUP_DS)}, sort_keys=True))
        return 0

    at = NAVIGATION_DS * 16 + PHASE_OFFSET
    phase = struct.unpack_from("<H", memory, at)[0]
    action_state = struct.unpack_from(
        "<H", memory, NAVIGATION_DS * 16 + ACTION_STATE_OFFSET)[0]
    cursor_x, cursor_y = struct.unpack_from(
        "<2h", memory, NAVIGATION_DS * 16 + CURSOR_X_OFFSET)
    marker_type, = struct.unpack_from(
        "<H", memory, NAVIGATION_DS * 16 + MARKER_TYPE_OFFSET)
    marker_flags, = struct.unpack_from(
        "<H", memory, NAVIGATION_DS * 16 + MARKER_FLAGS_OFFSET)
    map_scale, = struct.unpack_from("<H", memory,
                                    NAVIGATION_DS * 16 + MAP_SCALE_OFFSET)
    lookup_index, = struct.unpack_from(
        "<H", memory, NAVIGATION_DS * 16 + LOOKUP_INDEX_OFFSET)
    point_index, = struct.unpack_from(
        "<H", memory, NAVIGATION_DS * 16 + POINT_INDEX_OFFSET)
    state_92cf = memory[NAVIGATION_DS * 16 + STATE_92CF_OFFSET]
    state_92ce, = struct.unpack_from(
        "<H", memory, NAVIGATION_DS * 16 + STATE_92CE_OFFSET)
    state_92c4 = memory[NAVIGATION_DS * 16 + STATE_92C4_OFFSET]
    state_92c5 = memory[NAVIGATION_DS * 16 + STATE_92C5_OFFSET]
    state_92d6, = struct.unpack_from(
        "<H", memory, NAVIGATION_DS * 16 + STATE_92D6_OFFSET)
    state_92d8, = struct.unpack_from(
        "<H", memory, NAVIGATION_DS * 16 + STATE_92D8_OFFSET)
    state_92ea, = struct.unpack_from(
        "<H", memory, NAVIGATION_DS * 16 + STATE_92EA_OFFSET)
    state_92ec, = struct.unpack_from(
        "<H", memory, NAVIGATION_DS * 16 + STATE_92EC_OFFSET)
    state_92e0, = struct.unpack_from(
        "<H", memory, NAVIGATION_DS * 16 + STATE_92E0_OFFSET)
    discovery_mask, = struct.unpack_from(
        "<H", memory, NAVIGATION_DS * 16 + DISCOVERY_MASK_OFFSET)
    reveal_active, = struct.unpack_from(
        "<H", memory, NAVIGATION_DS * 16 + REVEAL_ACTIVE_OFFSET)
    reveal_type, = struct.unpack_from(
        "<H", memory, NAVIGATION_DS * 16 + REVEAL_TYPE_OFFSET)
    landing_marker_type, = struct.unpack_from(
        "<H", memory,
        NAVIGATION_DS * 16 + LANDING_MARKER_TYPE_OFFSET)
    landing_marker_flags, = struct.unpack_from(
        "<H", memory,
        NAVIGATION_DS * 16 + LANDING_MARKER_FLAGS_OFFSET)
    state_5e8c, = struct.unpack_from(
        "<H", memory, NAVIGATION_DS * 16 + STATE_5E8C_OFFSET)
    state_5e95, = struct.unpack_from(
        "<H", memory, NAVIGATION_DS * 16 + STATE_5E95_OFFSET)
    position_candidates = struct.unpack_from(
        "<2H", memory, NAVIGATION_DS * 16 + POSITION_CANDIDATES_OFFSET)
    state_931e, = struct.unpack_from(
        "<H", memory, NAVIGATION_DS * 16 + STATE_931E_OFFSET)
    enter_dispatch, = struct.unpack_from(
        "<H", memory, NAVIGATION_DS * 16 + ENTER_DISPATCH_OFFSET)
    zoom_in_dispatch, = struct.unpack_from(
        "<H", memory, NAVIGATION_DS * 16 + ZOOM_IN_DISPATCH_OFFSET)
    land_dispatch, = struct.unpack_from(
        "<H", memory, NAVIGATION_DS * 16 + LAND_DISPATCH_OFFSET)
    frame_callback, = struct.unpack_from(
        "<H", memory, NAVIGATION_DS * 16 + FRAME_CALLBACK_OFFSET)
    frame_setup_state, = struct.unpack_from(
        "<H", memory, NAVIGATION_DS * 16 + FRAME_SETUP_STATE_OFFSET)
    frame_setup_x, = struct.unpack_from(
        "<H", memory, NAVIGATION_DS * 16 + FRAME_SETUP_POSITION_OFFSET)
    frame_setup_y, = struct.unpack_from(
        "<H", memory, NAVIGATION_DS * 16 + FRAME_SETUP_POSITION_OFFSET + 2)
    frame_setup_target_x, = struct.unpack_from(
        "<H", memory, NAVIGATION_DS * 16 + FRAME_SETUP_TARGET_OFFSET)
    frame_setup_target_y, = struct.unpack_from(
        "<H", memory, NAVIGATION_DS * 16 + FRAME_SETUP_TARGET_OFFSET + 2)
    dgroup_frame_callback, = struct.unpack_from(
        "<H", memory, DGROUP_DS * 16 + FRAME_CALLBACK_OFFSET)
    selected_component, = struct.unpack_from(
        "<H", memory, NAVIGATION_DS * 16 + SELECTED_COMPONENT_OFFSET)
    component_base, = struct.unpack_from(
        "<H", memory, NAVIGATION_DS * 16 + COMPONENT_BASE_OFFSET)
    ship_x_high, ship_x_low, ship_y_high, ship_y_low = struct.unpack_from(
        "<4H", memory, NAVIGATION_DS * 16 + SHIP_X_HIGH_OFFSET)
    ship_x = (ship_x_high << 16) | ship_x_low
    ship_y = (ship_y_high << 16) | ship_y_low
    current_direction, target_direction, target_x, target_y = struct.unpack_from(
        "<4H", memory, NAVIGATION_DS * 16 + CURRENT_DIRECTION_OFFSET)
    orbit_angle, = struct.unpack_from(
        "<H", memory, NAVIGATION_DS * 16 + 0x98D8)
    vector_x_high, vector_x_low, vector_y_high, vector_y_low = struct.unpack_from(
        "<4H", memory, NAVIGATION_DS * 16 + VECTOR_X_HIGH_OFFSET)
    transit_remaining, transit_step_count, transit_step_delay = struct.unpack_from(
        "<3H", memory, NAVIGATION_DS * 16 + TRANSIT_REMAINING_OFFSET)
    dgroup_state = struct.unpack_from(
        "<5H", memory, DGROUP_DS * 16 + 0x8CFD)
    dgroup_state_9297 = memory[DGROUP_DS * 16 + 0x9297]
    dgroup_state_92c4 = memory[DGROUP_DS * 16 + 0x92C4]
    dgroup_state_92f4, = struct.unpack_from(
        "<H", memory, DGROUP_DS * 16 + 0x92F4)
    dgroup_state_9320, = struct.unpack_from(
        "<H", memory, DGROUP_DS * 16 + 0x9320)
    dgroup_state_92ea, dgroup_state_92ec = struct.unpack_from(
        "<2H", memory, DGROUP_DS * 16 + 0x92EA)
    dgroup_state_92e0, = struct.unpack_from(
        "<H", memory, DGROUP_DS * 16 + 0x92E0)
    dgroup_state_931e, = struct.unpack_from(
        "<H", memory, DGROUP_DS * 16 + 0x931E)
    if len(sys.argv) == 3:
        try:
            expected = int(sys.argv[2], 0)
        except ValueError:
            print("EXPECTED_PHASE must be an integer", file=sys.stderr)
            return 2
        if phase != expected:
            print(f"CAPPO navigation phase is {phase}, expected {expected}",
                  file=sys.stderr)
            return 1
    if compact:
        player_x, player_y = struct.unpack_from(
            "<2H", memory, NAVIGATION_DS * 16 + FRAME_SETUP_POSITION_OFFSET)
        facing = memory[NAVIGATION_DS * 16 + FRAME_SETUP_POSITION_OFFSET + 4]
        base = NAVIGATION_DS * 16
        dirty = memory[base + 0x9297]
        context, = struct.unpack_from("<H", memory, base + 0x8D75)
        selector, = struct.unpack_from("<H", memory, base + 0x9320)
        counter, = struct.unpack_from("<H", memory, base + 0x92F4)
        return_point, = struct.unpack_from("<H", memory, base + 0x92E4)
        seed, = struct.unpack_from("<H", memory, base + 0x92E0)
        print(f"phase={phase} action={action_state} player=({player_x},{player_y}) "
              f"facing={facing} setup_target=({frame_setup_target_x},{frame_setup_target_y}) "
              f"dungeon_phase={frame_setup_state} return_phase={state_931e} "
              f"event=0x{state_92d6:04X} aux=0x{state_92d8:04X} "
              f"dirty=0x{dirty:02X} return=0x{state_92ea:04X} "
              f"dispatch_context=0x{context:04X} selector={selector} "
              f"counter={counter} return_point={return_point} seed={seed}")
        return 0
    print(f"CAPPO navigation phase DS:{NAVIGATION_DS:04X}:98E0={phase}; "
          f"action state DS:{NAVIGATION_DS:04X}:98BA={action_state}; "
          f"map_scale={map_scale}; map_cursor=({cursor_x},{cursor_y}); "
          f"lookup_index={lookup_index}; point_index={point_index}; "
          f"event_word_92ce=0x{state_92ce:04X}; "
          f"state_92cf=0x{state_92cf:02X}; "
          f"state_92c4=0x{state_92c4:02X}; state_92c5=0x{state_92c5:02X}; "
          f"state_92d6=0x{state_92d6:04X}; state_92d8=0x{state_92d8:04X}; "
          f"nav_transition_fields_92ea_92ec_92e0=(0x{state_92ea:04X},"
          f"0x{state_92ec:04X},0x{state_92e0:04X}); "
          f"discovery_mask=0x{discovery_mask:04X}; "
          f"state_5e8c=0x{state_5e8c:04X}; "
          f"state_931e=0x{state_931e:04X}; "
          f"position_5e95=0x{state_5e95:04X}; "
          f"position_candidates=(0x{position_candidates[0]:04X},"
          f"0x{position_candidates[1]:04X}); "
          f"enter_dispatch=0x{enter_dispatch:04X}; "
          f"zoom_in_dispatch=0x{zoom_in_dispatch:04X}; "
          f"land_dispatch=0x{land_dispatch:04X}; "
          f"frame_callback_{NAVIGATION_DS:04X}:8D5B=0x{frame_callback:04X}; "
          f"frame_setup_{NAVIGATION_DS:04X}=(state:0x{frame_setup_state:04X},"
          f"position:({frame_setup_x:04X},{frame_setup_y:04X}),"
          f"target:({frame_setup_target_x:04X},{frame_setup_target_y:04X}),"
          f"coordinates_are_words:true); "
          f"frame_callback_{DGROUP_DS:04X}:8D5B=0x{dgroup_frame_callback:04X}; "
          f"selected_component=0x{selected_component:04X}; "
          f"component_base=0x{component_base:04X}; "
          f"landing_request=(marker_type:{landing_marker_type},"
          f"marker_flags:{landing_marker_flags}); "
          f"point_metadata=(marker_type:{marker_type},"
          f"marker_flags:{marker_flags}); "
          f"marker_pair=({marker_type},{marker_flags}); "
          f"reveal_active={reveal_active}; reveal_type={reveal_type}; "
          f"ship_position_16_16=(0x{ship_x:08X},0x{ship_y:08X}); "
          f"direction=(0x{current_direction:04X}->0x{target_direction:04X}); "
          f"route_target=({target_x if target_x < 0x8000 else target_x - 0x10000},"
          f"{target_y if target_y < 0x8000 else target_y - 0x10000}); "
          f"orbit_angle=0x{orbit_angle:04X}; "
          f"vector_16_16=(0x{vector_x_high:04X}{vector_x_low:04X},"
          f"0x{vector_y_high:04X}{vector_y_low:04X}); "
          f"transit=(remaining:{transit_remaining},steps:{transit_step_count},"
          f"delay:{transit_step_delay}); "
          f"DGROUP:{DGROUP_DS:04X} state_8cfd_8cff_8d01_8d03_8d05="
          f"({','.join(f'0x{x:04X}' for x in dgroup_state)}); "
          f"DGROUP_state_9297=0x{dgroup_state_9297:02X}; "
          f"DGROUP_state_92c4=0x{dgroup_state_92c4:02X}; "
          f"DGROUP_state_92f4=0x{dgroup_state_92f4:04X}; "
          f"DGROUP_state_9320=0x{dgroup_state_9320:04X}; "
          f"DGROUP_transition_fields_92ea_92ec_92e0_931e="
          f"(0x{dgroup_state_92ea:04X},0x{dgroup_state_92ec:04X},"
          f"0x{dgroup_state_92e0:04X},0x{dgroup_state_931e:04X}); "
          f"point_data=({marker_type},{marker_flags})")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
