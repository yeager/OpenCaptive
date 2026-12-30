import contextlib
import io
import json
import os
from pathlib import Path
import runpy
import subprocess
import sys
import tempfile
import unittest
from unittest.mock import patch


SCRIPT = Path(__file__).resolve().parents[1] / 'tools' / 'audit_captive_landings.py'
AUDIT = runpy.run_path(str(SCRIPT))['main']
COMPARE = AUDIT.__globals__['compare_static_original']
ORACLE = runpy.run_path(str(SCRIPT.with_name('verify_captive_isolated_oracle.py')))


class LandingAuditTests(unittest.TestCase):
    def test_sealed_interior_recovery_requires_its_own_save(self):
        for saved in (False, True):
            output = io.StringIO()
            lines = [
                'Native point 7 interior handoff verified',
                'Native point 7 sealed interior pause recovery: verified',
                'Native point 7 loaded sealed pause exit verified',
                'Native point 7 interior walk failed',
            ]
            if saved:
                lines.append('Native point 7 sealed interior save verified')
            result = subprocess.CompletedProcess([], 1, '\n'.join(lines))
            with patch.object(sys, 'argv', ['audit', 'game', 'data', '--route', '7',
                    '--check-interior', '--check-saves', '--json']), \
                 patch('subprocess.run', return_value=result), \
                 contextlib.redirect_stdout(output):
                self.assertEqual(AUDIT(), 1)
            report = json.loads(output.getvalue())['seeds'][0]
            self.assertEqual(report['sealed_interior_save_checks'], [7] if saved else [])
            if not saved:
                self.assertEqual(report['outcomes'], {'sealed interior save not verified': [7]})

    def test_occupied_entry_match_does_not_count_as_handoff(self):
        output = io.StringIO()
        evidence = ('Native setup goal remains occupied after 4096 ticks: goal=(52,19) party=(51,19)\n'
                    'Native point 59 route audit: setup walk failed\n')
        result = subprocess.CompletedProcess([], 1, evidence)
        with patch.object(sys, 'argv', ['audit', 'game', 'data', '--route', '59',
                '--check-setup', '--check-interior', '--compare-handoff-original',
                'gm', 'cappo', 'helper', '--json']), \
             patch('subprocess.run', return_value=result), \
             patch.dict(AUDIT.__globals__, compare_handoff_original=lambda paths, text: True), \
             contextlib.redirect_stdout(output):
            self.assertEqual(AUDIT(), 1)
        summary = json.loads(output.getvalue())['seeds'][0]
        self.assertEqual(summary['occupied_entry_comparisons'], {'59': True})
        self.assertEqual(summary['handoff_comparisons'], {})
        self.assertEqual(summary['live_setup'], [])

    def test_isolated_oracle_uses_verified_entry_position(self):
        outputs = [
            'Landing parameters ax=0001 bx=0002 cx=0002 dx=0003\nNative LAND entered point 68 ',
            'Original entry position=48,0\nCAPPO setup executions=2, differences=0, fields={}\n'
            'Live entry steps compared=4',
            'Map directions checked=8000\nStatic return connectivity: start=(48, 0)',
            'Boundary steps=4',
        ]
        calls = []
        def run(command, **kwargs):
            calls.append(command)
            return subprocess.CompletedProcess(command, 0, outputs[len(calls) - 1], '')
        argv = ['oracle', 'game', 'data', 'gm', 'cappo', 'helper', '--live-boundary',
                '--return-connectivity', '--route', '68']
        with patch.object(sys, 'argv', argv), patch('subprocess.run', side_effect=run), \
             contextlib.redirect_stdout(io.StringIO()):
            self.assertEqual(ORACLE['main'](), 0)
        self.assertIn('--check-entry-steps', calls[1])
        at = calls[2].index('--return-start')
        self.assertEqual(calls[2][at + 1:at + 3], ['48', '0'])
        for invalid in ('', 'Original entry position=64,0',
                        'Original entry position=1,0\nOriginal entry position=2,0'):
            with self.assertRaises(ValueError):
                ORACLE['entry_position'](invalid)

    def test_wait_budget_is_validated_and_fingerprinted(self):
        with tempfile.TemporaryDirectory() as directory:
            root = Path(directory)
            data = root / 'data'
            data.mkdir()
            game = root / 'game'
            game.write_bytes(b'fixture')
            argv = ['audit', str(game), str(data), '--seed', '7', '--route', '1',
                    '--checkpoint', str(root / 'checkpoint.json'), '--json']
            def audit(args, seed):
                return 0, [], {'seed': seed, 'status': 0}
            with patch.object(sys, 'argv', argv + ['--sealed-wait-ticks', '8']), \
                 patch.dict(AUDIT.__globals__, audit_seed=audit), \
                 contextlib.redirect_stdout(io.StringIO()):
                self.assertEqual(AUDIT(), 0)
            for value in ('0', '65537', '9'):
                with patch.object(sys, 'argv', argv + ['--sealed-wait-ticks', value]), \
                     contextlib.redirect_stderr(io.StringIO()):
                    with self.assertRaises(SystemExit) as error:
                        AUDIT()
                self.assertEqual(error.exception.code, 2)
            for value in ('0', '65537', '9'):
                with patch.object(sys, 'argv', argv + ['--sealed-wait-ticks', '8',
                        '--return-wait-ticks', value]), contextlib.redirect_stderr(io.StringIO()):
                    with self.assertRaises(SystemExit) as error:
                        AUDIT()
                self.assertEqual(error.exception.code, 2)

    def test_failed_interior_distinguishes_a_sealed_wait(self):
        for wait, expected in (
            ('ticks=4096 passage=0 moved=0 result=0', 'live interior sealed after bounded wait'),
            ('ticks=8 passage=0 moved=0 result=1', 'live interior walk failed'),
            ('ticks=8 passage=1 moved=1 result=0', 'live interior walk failed'),
        ):
            output = io.StringIO()
            result = subprocess.CompletedProcess([], 1, '\n'.join([
                f'Native point 7 sealed wait: {wait}',
                'Native point 7 interior walk failed',
            ]))
            with patch.object(sys, 'argv', ['audit', 'game', 'data', '--route', '7',
                    '--check-interior', '--json']), patch('subprocess.run', return_value=result), \
                    contextlib.redirect_stdout(output):
                self.assertEqual(AUDIT(), 1)
            self.assertEqual(json.loads(output.getvalue())['seeds'][0]['outcomes'],
                             {expected: [7]})

    def test_verified_setup_does_not_hide_sealed_interior(self):
        evidence = ('Native point 7 setup walk: handoff passed (23 steps, 1 openings)\n'
                    'Native point 7 live setup walk verified (40 ticks, 0 replans)\n'
                    'Native point 7 interior handoff verified\n'
                    'Native point 7 walking checkpoint verified\n'
                    'Native point 7 sealed wait: ticks=4096 passage=0 moved=0 result=0\n'
                    'Native point 7 interior walk failed\n'
                    'Native point 7 route audit: setup walk failed\n')
        output = io.StringIO()
        with patch.object(sys, 'argv', ['audit', 'game', 'data', '--route', '7',
                '--check-setup', '--check-interior', '--json']), \
             patch('subprocess.run', return_value=subprocess.CompletedProcess([], 1, evidence)), \
             contextlib.redirect_stdout(output):
            self.assertEqual(AUDIT(), 1)
        report = json.loads(output.getvalue())['seeds'][0]
        self.assertEqual(report['live_setup'], [7])
        self.assertEqual(report['live_interior'], [])
        self.assertEqual(report['outcomes'], {'live interior sealed after bounded wait': [7]})

    def test_sealed_entry_requires_wait_save(self):
        lines = [
            'Native point 7 save/load round trip passed',
            'Native point 7 flight checkpoint continuity verified',
            'Native point 7 live setup walk verified (5 ticks, 0 replans)',
            'Native point 7 interior handoff verified',
            'Native point 7 walking checkpoint verified',
            'Native point 7 sealed wait: ticks=8 passage=1 moved=1 result=0',
            'Native point 7 interior walk verified (3 steps, 1 attempts)',
            'Native point 7 route check passed at (1,0)',
        ]
        for moved in (False, True):
            for saved in (False, True):
                output = io.StringIO()
                current = [line.replace('moved=1', f'moved={int(moved)}') for line in lines]
                result = subprocess.CompletedProcess([], 0, '\n'.join(current + (
                    ['Native point 7 sealed wait save verified'] if saved else [])))
                with patch.object(sys, 'argv', ['audit', 'game', 'data', '--route', '7',
                        '--check-interior', '--check-saves', '--json']), \
                     patch('subprocess.run', return_value=result), contextlib.redirect_stdout(output):
                    self.assertEqual(AUDIT(), 0 if saved else 1)
                summary = json.loads(output.getvalue())['seeds'][0]
                self.assertEqual(summary['sealed_waits']['7']['ticks'], 8)

    def test_sealed_recovery_requires_loaded_exit(self):
        lines = [
            'Native point 7 save/load round trip passed',
            'Native point 7 flight checkpoint continuity verified',
            'Native point 7 live setup walk verified (5 ticks, 0 replans)',
            'Native point 7 interior handoff verified',
            'Native point 7 walking checkpoint verified',
            'Native point 7 sealed wait: ticks=8 passage=0 moved=0 result=0',
            'Native point 7 sealed wait save verified',
            'Native point 7 sealed edge recovery verified',
            'Native point 7 interior walk verified (3 steps, 1 attempts)',
            'Native point 7 route check passed at (1,0)',
        ]
        for loaded in (False, True):
            output = io.StringIO()
            result = subprocess.CompletedProcess([], 0, '\n'.join(lines + (
                ['Native point 7 loaded sealed pause exit verified'] if loaded else [])))
            with patch.object(sys, 'argv', ['audit', 'game', 'data', '--route', '7',
                    '--check-interior', '--check-saves', '--json']), \
                 patch('subprocess.run', return_value=result), contextlib.redirect_stdout(output):
                self.assertEqual(AUDIT(), 0 if loaded else 1)

    def test_checkpoint_resumes_and_rejects_changed_inputs(self):
        with tempfile.TemporaryDirectory() as directory:
            root = Path(directory)
            data = root / 'data'
            data.mkdir()
            media = data / 'local.dat'
            media.write_bytes(b'local fixture')
            game = root / 'game'
            game.write_bytes(b'game fixture')
            checkpoint = root / 'checkpoint.json'
            argv = ['audit', str(game), str(data), '--seed', '7', '--seed', '8',
                    '--route', '1', '--checkpoint', str(checkpoint), '--json']
            calls = []

            def audit(args, seed):
                calls.append(seed)
                return 0, ['report'], {'seed': seed, 'status': 0, 'outcomes': {'passed': [1]}}

            with patch.object(sys, 'argv', argv), patch.dict(AUDIT.__globals__, audit_seed=audit), \
                 contextlib.redirect_stdout(io.StringIO()):
                self.assertEqual(AUDIT(), 0)
                self.assertEqual(AUDIT(), 0)
            self.assertEqual(calls, [7, 8])
            media.write_bytes(b'changed fixture')
            with patch.object(sys, 'argv', argv), contextlib.redirect_stderr(io.StringIO()):
                with self.assertRaises(SystemExit) as error:
                    AUDIT()
            self.assertEqual(error.exception.code, 2)

    def test_checkpoint_retries_execution_errors(self):
        with tempfile.TemporaryDirectory() as directory:
            root = Path(directory)
            data = root / 'data'
            data.mkdir()
            game = root / 'game'
            game.write_bytes(b'fixture')
            argv = ['audit', str(game), str(data), '--seed', '7', '--route', '1',
                    '--checkpoint', str(root / 'checkpoint.json'), '--json']
            calls = []

            def audit(args, seed):
                calls.append(seed)
                status = 2 if len(calls) == 1 else 0
                return status, [], {'seed': seed, 'status': status}

            with patch.object(sys, 'argv', argv), patch.dict(AUDIT.__globals__, audit_seed=audit), \
                 contextlib.redirect_stdout(io.StringIO()):
                self.assertEqual(AUDIT(), 2)
                self.assertEqual(AUDIT(), 0)
            self.assertEqual(calls, [7, 7])

    def test_walk_diagnostics_exclude_raw_map_values(self):
        parse = AUDIT.__globals__['parse_walk_diagnostics']
        detail = parse([
            'Native point 7 automatic edge failure: stage=idle_clock initial_phase=0 counter=0 final_phase=0 dirty=0 ticks=256',
            'Native point 7 initial interior waited 256 ticks, available=0',
            'Native point 7 sealed turn wait: turns=1 ticks=256 available=0',
            'Native point 7 sealed turn wait: turns=2 ticks=12 available=1',
            'Native interior walk has no suitable waypoint from (48,0), max distance=0 power=1',
            'Native interior neighbor: direction=2 code=7 flags=0 type=0 movable=0 occupied=1',
            'Native interior walk stopped at (2,1), goal=(4,1), steps=2 attempts=3',
            'Phase-three edge round trip failed (phase=2, dirty=0)',
            'Native step did not reach (11,0): actual=(12,0) facing=3 mode=2 cooldown=0 movable=0 occupied=0 power=1 origin=32/192 target=32/192',
            'Native point 7 return path waited 58 ticks, available=0',
            'Phase-three return check failed at (12,0), goal=11, steps=2, remaining=0',
            'Native point 7 carving detour candidates=36 reachable=0 walked=0 initialized=0 started=0 finished=0',
            'Native point 7 natural return clock: phase=0 waited=0',
            'Native point 7 natural return clock: phase=1 waited=100',
        ])
        self.assertEqual(detail['interior_start']['neighbors']['2'],
                         {'movable': False, 'occupied': True})
        self.assertEqual(detail['automatic_edge_failures'], [{
            'stage': 'idle_clock', 'initial_phase': 0, 'counter': 0,
            'final_phase': 0, 'dirty': 0, 'ticks': 256,
        }])
        self.assertEqual(detail['initial_wait'], {'ticks': 256, 'available': False})
        self.assertEqual(detail['sealed_turn_waits'], [
            {'turns': 1, 'ticks': 256, 'available': False},
            {'turns': 2, 'ticks': 12, 'available': True},
        ])
        self.assertEqual(detail['interior_stop']['goal'], [4, 1])
        self.assertEqual(detail['return_edge'], {'phase': 2, 'dirty': 0})
        self.assertEqual(detail['return_stop']['goal'], [11, 0])
        self.assertEqual(detail['last_blocked_step']['target'], [11, 0])
        self.assertTrue(detail['last_blocked_step']['origin_marked'])
        self.assertTrue(detail['last_blocked_step']['target_marked'])
        self.assertFalse(detail['last_blocked_step']['occupied'])
        self.assertEqual(detail['return_waits'][0]['ticks'], 58)
        self.assertEqual(detail['carving_detours'][0]['reachable'], 0)
        self.assertEqual(detail['carving_detours'][0]['candidates'], 36)
        self.assertEqual(detail['natural_return_clocks'],
                         [{'phase': 0, 'waited': 0}, {'phase': 1, 'waited': 100}])
        self.assertNotIn('code', json.dumps(detail))
        self.assertEqual(parse(['unrelated output']), {})

    def test_continuous_walk_requires_setup_handoff_and_interior(self):
        for setup, handoff, interior in ((True, True, True), (False, True, True),
                                         (True, False, True), (True, True, False)):
            lines = ['Native point 7 route check passed at (1,0)']
            if setup:
                lines.append('Native point 7 live setup walk verified (5 ticks, 0 replans)')
            if handoff:
                lines.append('Native point 7 interior handoff verified')
            if interior:
                lines.append('Native point 7 interior walk verified (3 steps, 1 attempts)')
            result = subprocess.CompletedProcess([], 0, '\n'.join(lines))
            output = io.StringIO()
            with patch.object(sys, 'argv', ['audit', 'game', 'data', '--route', '7',
                    '--check-interior', '--json']), patch('subprocess.run', return_value=result), \
                 contextlib.redirect_stdout(output):
                AUDIT()
            summary = json.loads(output.getvalue())['seeds'][0]
            self.assertEqual(summary['continuous_setup_interior'],
                             [7] if setup and handoff and interior else [])

    def test_recovered_walk_is_separate_from_continuous_walk(self):
        result = subprocess.CompletedProcess([], 0, '\n'.join([
            'Native live walk stopped at (2,1), tick 9, result=1',
            'Pending placement pass at ring offset 8 (reason=source marker)',
            'Native point 7 route check passed at (1,0)',
            'Native point 7 live setup walk verified (5 ticks, 0 replans)',
            'Native point 7 interior handoff verified',
            'Native point 7 walking checkpoint verified',
            'Native point 7 interior walk verified (3 steps, 3 attempts)',
            'Native point 7 interior recovery steps verified (1 steps)',
            'Native point 7 return recovery steps verified (2 steps)',
            'Native point 7 interior recovery adjustments verified (1 adjustments)',
            'Native point 7 return recovery adjustments verified (3 adjustments)',
            'Phase-three live return walk verified (3 steps)',
            'Native point 7 boundary recovery: passed',
        ]))
        output = io.StringIO()
        with patch.object(sys, 'argv', ['audit', 'game', 'data', '--route', '7',
                '--check-placement-recovery', '--json']), patch('subprocess.run', return_value=result), \
             contextlib.redirect_stdout(output):
            self.assertEqual(AUDIT(), 0)
        summary = json.loads(output.getvalue())['seeds'][0]
        self.assertEqual(summary['outcomes'], {'passed': [7]})
        self.assertEqual(summary['interior_recovery_steps'], {'7': 1})
        self.assertEqual(summary['return_recovery_steps'], {'7': 2})
        self.assertEqual(summary['interior_recovery_adjustments'], {'7': 1})
        self.assertEqual(summary['return_recovery_adjustments'], {'7': 3})
        self.assertEqual(summary['continuous_setup_interior'], [])

    def test_setup_recovery_is_excluded_from_continuous_walk(self):
        result = subprocess.CompletedProcess([], 0, '\n'.join([
            'Native point 7 setup placement recovery verified',
            'Native point 7 route check passed at (1,0)',
            'Native point 7 live setup walk verified (5 ticks, 1 replans)',
            'Native point 7 interior handoff verified',
            'Native point 7 walking checkpoint verified',
            'Native point 7 interior walk verified (3 steps, 1 attempts)',
            'Phase-three live return walk verified (3 steps)',
            'Native point 7 boundary recovery: passed',
        ]))
        output = io.StringIO()
        with patch.object(sys, 'argv', ['audit', 'game', 'data', '--route', '7',
                '--check-setup', '--check-interior', '--check-placement-recovery', '--json']), \
             patch('subprocess.run', return_value=result), contextlib.redirect_stdout(output):
            self.assertEqual(AUDIT(), 0)
        summary = json.loads(output.getvalue())['seeds'][0]
        self.assertEqual(summary['setup_placement_recoveries'], [7])
        self.assertEqual(summary['continuous_setup_interior'], [])

    def test_continuous_reentry_excludes_simulated_clock(self):
        for live in (False, True):
            lines = [
                'Native point 7 route check passed at (1,0)',
                'Native point 7 live setup walk verified (5 ticks, 0 replans)',
                'Native point 7 interior handoff verified',
                'Native point 7 walking checkpoint verified',
                'Native point 7 interior walk verified (3 steps, 1 attempts)',
                'Phase-three live return walk verified (3 steps)',
                'Native point 7 boundary recovery: passed',
                'Native point 7 walked reentry verified (clock=live)' if live else
                'Native point 7 walked reentry simulated',
            ]
            result = subprocess.CompletedProcess([], 0, '\n'.join(lines))
            output = io.StringIO()
            with patch.object(sys, 'argv', ['audit', 'game', 'data', '--route', '7',
                    '--check-interior', '--check-reentry', '--json']), \
                 patch('subprocess.run', return_value=result), contextlib.redirect_stdout(output):
                AUDIT()
            summary = json.loads(output.getvalue())['seeds'][0]
            self.assertEqual(summary['continuous_reentry'], [7] if live else [])

    def test_every_step_requires_matching_save_count(self):
        for count, iris_saves, expected in ((2, 4, 0), (1, 4, 1), (2, 3, 1)):
            result = subprocess.CompletedProcess([], 0,
                'Native point 7 save/load round trip passed\n'
                'Native point 7 flight checkpoint continuity verified\n'
                'Native point 7 live setup walk verified (5 ticks, 0 replans)\n'
                'Native point 7 interior handoff verified\n'
                'Native point 7 walking checkpoint verified\n'
                'Native point 7 setup walk: handoff passed (2 steps, 1 openings)\n'
                f'Native point 7 step saves verified ({count} steps)\n'
                f'Native point 7 iris corner saves verified (1 openings, {iris_saves} saves)\n'
                'Native point 7 route check passed at (1,0)\n')
            output = io.StringIO()
            with patch.object(sys, 'argv', ['audit', 'game', 'data', '--route', '7',
                    '--check-every-step', '--json']), patch('subprocess.run', return_value=result), \
                 contextlib.redirect_stdout(output):
                self.assertEqual(AUDIT(), expected)
            summary = json.loads(output.getvalue())['seeds'][0]
            self.assertEqual(summary['step_save_checks'], [7] if expected == 0 else [])

    def test_interior_step_saves_must_match_walk(self):
        for saved_steps, expected in ((3, 0), (2, 1), (None, 1)):
            lines = [
                'Native point 7 save/load round trip passed',
                'Native point 7 flight checkpoint continuity verified',
                'Native point 7 live setup walk verified (5 ticks, 0 replans)',
                'Native point 7 interior handoff verified',
                'Native point 7 walking checkpoint verified',
                'Native point 7 setup walk: handoff passed (2 steps, 1 openings)',
                'Native point 7 step saves verified (2 steps)',
                'Native point 7 iris corner saves verified (1 openings, 4 saves)',
                'Native point 7 interior walk verified (3 steps, 3 attempts)',
                'Native point 7 route check passed at (1,0)',
            ]
            if saved_steps is not None:
                lines.append(f'Native point 7 interior step saves verified ({saved_steps} steps)')
            result = subprocess.CompletedProcess([], 0, '\n'.join(lines))
            output = io.StringIO()
            with patch.object(sys, 'argv', ['audit', 'game', 'data', '--route', '7',
                    '--check-every-step', '--check-interior', '--json']), \
                 patch('subprocess.run', return_value=result), contextlib.redirect_stdout(output):
                self.assertEqual(AUDIT(), expected)
            summary = json.loads(output.getvalue())['seeds'][0]
            self.assertEqual(summary['interior_step_save_checks'], [7] if expected == 0 else [])

    def test_return_step_saves_must_match_walk(self):
        for saved_steps, expected in ((3, 0), (2, 1), (None, 1)):
            lines = [
                'Native point 7 save/load round trip passed',
                'Native point 7 flight checkpoint continuity verified',
                'Native point 7 live setup walk verified (5 ticks, 0 replans)',
                'Native point 7 interior handoff verified',
                'Native point 7 walking checkpoint verified',
                'Native point 7 setup walk: handoff passed (2 steps, 1 openings)',
                'Native point 7 step saves verified (2 steps)',
                'Native point 7 iris corner saves verified (1 openings, 4 saves)',
                'Phase-three return edge reached in 3 steps and saved',
                'Phase-three live return walk verified (5 ticks)',
                'Native point 7 boundary recovery: passed',
                'Native point 7 route check passed at (1,0)',
            ]
            if saved_steps is not None:
                lines.append(f'Native point 7 return step saves verified ({saved_steps} steps)')
            result = subprocess.CompletedProcess([], 0, '\n'.join(lines))
            output = io.StringIO()
            with patch.object(sys, 'argv', ['audit', 'game', 'data', '--route', '7',
                    '--check-every-step', '--check-return', '--json']), \
                 patch('subprocess.run', return_value=result), contextlib.redirect_stdout(output):
                self.assertEqual(AUDIT(), expected)
            summary = json.loads(output.getvalue())['seeds'][0]
            self.assertEqual(summary['return_step_save_checks'], [7] if expected == 0 else [])

    def test_interior_placement_failure_is_reported_at_the_right_stage(self):
        result = subprocess.CompletedProcess([], 1,
            'Native live walk stopped at (2,3), tick 4, result 1\n'
            'Native live event: placement=1 offset=16 reason=source marker\n'
            'Native point 7 interior walk failed\n'
            'Native point 7 route audit: setup walk failed\n')
        output = io.StringIO()
        with patch.object(sys, 'argv', ['audit', 'game', 'data', '--route', '7',
                '--check-setup', '--check-interior', '--json']), \
             patch('subprocess.run', return_value=result), contextlib.redirect_stdout(output):
            self.assertEqual(AUDIT(), 1)
        self.assertEqual(json.loads(output.getvalue())['seeds'][0]['outcomes'],
                         {'live interior stopped at pending placement pass': [7]})

    def test_marker_retry_directions_are_reported_without_marking_walk_success(self):
        result = subprocess.CompletedProcess([], 1,
            'Pending placement pass at ring offset 16 (reason=source marker)\n'
            'Marker retry directions: mask=4\n'
            'Native point 7 interior walk failed\n'
            'Native point 7 route audit: setup walk failed\n')
        output = io.StringIO()
        with patch.object(sys, 'argv', ['audit', 'game', 'data', '--route', '7',
                '--check-setup', '--check-interior', '--explain-setup', '--json']), \
             patch('subprocess.run', return_value=result), contextlib.redirect_stdout(output):
            self.assertEqual(AUDIT(), 1)
        summary = json.loads(output.getvalue())['seeds'][0]
        self.assertEqual(summary['marker_retry_directions'], {'7': 4})
        self.assertEqual(summary['live_interior'], [])

    def test_required_landing_cannot_pass_as_an_unmarked_route(self):
        result = subprocess.CompletedProcess([], 1,
            'Native point 7 route audit: no landing marker\n')
        for flags, status, outcome in (([], 0, 'no landing marker'),
                (['--require-landing'], 1, 'required landing marker missing')):
            output = io.StringIO()
            with patch.object(sys, 'argv', ['audit', 'game', 'data', '--route', '7',
                    '--json', *flags]), patch('subprocess.run', return_value=result), \
                 contextlib.redirect_stdout(output):
                self.assertEqual(AUDIT(), status)
            summary = json.loads(output.getvalue())['seeds'][0]
            self.assertEqual(summary['outcomes'], {outcome: [7]})

    def test_summary_aggregates_checks_and_identifies_unresolved_routes(self):
        summaries = [
            {"seed": 1, "routes_checked": 3,
             "outcomes": {"passed": [1], "no landing marker": [2],
                          "setup waypoint unreachable": [3]}, "save_load": [1, 3],
             "static_comparisons": {3: "original reachable=False, native reachable=False"},
             "walked_return_clock_phases": {1: 0, 3: 1}},
            {"seed": 2, "routes_checked": 2,
             "outcomes": {"passed": [1, 2]}, "save_load": [1, 2],
             "walked_return_clock_phases": {2: 0}},
            {"seed": 3, "error": "audit could not run"},
        ]
        report = AUDIT.__globals__['aggregate_report'](summaries)
        self.assertIn("Routes checked: 5", report)
        self.assertIn("passed: 3", report)
        self.assertIn("save_load: 4", report)
        self.assertIn("walked return clock phase 0: 2", report)
        self.assertIn("walked return clock phase 1: 1", report)
        self.assertIn("seed 1: setup waypoint unreachable 3", report)
        self.assertIn("seed 3: audit could not run", report)
        self.assertIn("seed 1, route 3: original reachable=False, native reachable=False", report)

    def test_summary_and_json_are_mutually_exclusive(self):
        with patch.object(sys, 'argv', ['audit', 'game', 'data', '--summary', '--json']), \
             contextlib.redirect_stderr(io.StringIO()), self.assertRaises(SystemExit) as error:
            AUDIT()
        self.assertEqual(error.exception.code, 2)

    def test_walked_return_clock_phase_is_reported(self):
        result = subprocess.CompletedProcess([], 0,
            'Native point 7 walked return clock phase 0\n'
            'Native point 7 walked reentry simulated\n'
            'Native point 7 route check passed at (2,3)\n')
        output = io.StringIO()
        with patch.object(sys, 'argv', ['audit', 'game', 'data', '--route', '7',
                '--check-reentry', '--json']), patch('subprocess.run', return_value=result), \
             contextlib.redirect_stdout(output):
            AUDIT()
        summary = json.loads(output.getvalue())['seeds'][0]
        self.assertEqual(summary['walked_return_clock_phases'], {'7': 0})
        self.assertEqual(summary['simulated_reentry_clocks'], [7])
        self.assertEqual(summary['reentry_checkpoints'], [])

    def test_walking_checkpoint_is_reported(self):
        result = subprocess.CompletedProcess([], 0,
            'Native point 7 walking checkpoint verified\n'
            'Native point 7 route check passed at (2,3)\n')
        output = io.StringIO()
        with patch.object(sys, 'argv', ['audit', 'game', 'data', '--route', '7',
                '--check-setup', '--json']), patch('subprocess.run', return_value=result), \
             contextlib.redirect_stdout(output):
            AUDIT()
        self.assertEqual(json.loads(output.getvalue())['seeds'][0]['walking_checkpoints'], [7])

    def test_seed_range_is_inclusive_and_deduplicated(self):
        visited = []

        def audit(args, seed):
            visited.append(seed)
            return 0, [], {'seed': seed}

        output = io.StringIO()
        with patch.object(sys, 'argv', ['audit', 'game', 'data', '--seed', '2',
                '--seed-range', '0', '3', '--json']), \
             patch.dict(AUDIT.__globals__, {'audit_seed': audit}), contextlib.redirect_stdout(output):
            self.assertEqual(AUDIT(), 0)
        self.assertEqual(visited, [2, 0, 1, 3])
        self.assertEqual(len(json.loads(output.getvalue())['seeds']), 4)

    def test_invalid_seed_ranges_are_rejected(self):
        for first, last in [('3', '2'), ('-1', '2'), ('0', '65536')]:
            with patch.object(sys, 'argv', ['audit', 'game', 'data', '--seed-range', first, last]), \
                 contextlib.redirect_stderr(io.StringIO()), self.assertRaises(SystemExit) as error:
                AUDIT()
            self.assertEqual(error.exception.code, 2)

    def test_selected_routes_are_deduplicated_and_explained(self):
        visited = []

        def run(command, **kwargs):
            index = int(command[-1])
            visited.append(index)
            return subprocess.CompletedProcess(command, 1,
                'Native live walk stopped at (2,3), tick 4, result 1\n'
                'Pending placement pass at ring offset 16 (source=aa flags=00 timer=01)\n')

        output = io.StringIO()
        with patch.object(sys, 'argv', ['audit', 'game', 'data', '--route', '23',
                                        '--route', '8', '--route', '23', '--explain-setup']), \
             patch('subprocess.run', side_effect=run), contextlib.redirect_stdout(output):
            self.assertEqual(AUDIT(), 1)
        self.assertEqual(visited, [8, 23])
        self.assertIn('Route 8 Native live walk stopped at (2,3), tick 4', output.getvalue())
        self.assertIn('Route 23 Pending placement pass at ring offset 16', output.getvalue())
        self.assertNotIn('source=aa', output.getvalue())

    def test_audit_ignores_inherited_game_profile_and_flags(self):
        def run(command, **kwargs):
            env = kwargs['env']
            self.assertNotIn('OPEN_CAPTIVE_TRANSIT_CHECK', env)
            self.assertNotIn('OPEN_CAPTIVE_VERIFY_RETURN_WALK', env)
            self.assertEqual(env['HOME'], env['OPEN_CAPTIVE_SAVE_DIR'])
            self.assertNotEqual(env['HOME'], '/private/profile')
            return subprocess.CompletedProcess(command, 1,
                'Native point 1 route audit: no landing marker\n')

        with patch.dict(os.environ, {'HOME': '/private/profile',
                'OPEN_CAPTIVE_SAVE_DIR': '/private/saves',
                'OPEN_CAPTIVE_TRANSIT_CHECK': '1',
                'OPEN_CAPTIVE_VERIFY_RETURN_WALK': '1'}), \
             patch.object(sys, 'argv', ['audit', 'game', 'data', '--route', '1']), \
             patch('subprocess.run', side_effect=run), contextlib.redirect_stdout(io.StringIO()):
            self.assertEqual(AUDIT(), 0)

    def test_invalid_route_is_rejected(self):
        with patch.object(sys, 'argv', ['audit', 'game', 'data', '--route', '151']), \
             contextlib.redirect_stderr(io.StringIO()), self.assertRaises(SystemExit) as error:
            AUDIT()
        self.assertEqual(error.exception.code, 2)

    def test_route_parameters_exclude_diagnostic_landings(self):
        select = AUDIT.__globals__['landing_parameters_for_route']
        actual = 'Landing parameters ax=0002 bx=002a cx=0002 dx=0000 route=43'
        fixture = 'Landing parameters ax=0000 bx=0000 cx=0002 dx=0000 route=1'
        self.assertEqual(select(actual + '\n' + fixture, 43), actual)
        self.assertEqual(select(actual + '\n' + fixture, 4), '')
        self.assertEqual(select('Landing parameters ax=0001', 43),
                         'Landing parameters ax=0001')

    def test_handoff_comparison_requires_original_execution(self):
        compare = AUDIT.__globals__['compare_handoff_original']
        paths = ['gm', 'cappo', 'helper']
        output = 'Landing parameters ax=0001 bx=0002 cx=0002 dx=0003\n'
        self.assertFalse(compare(paths, ''))
        self.assertFalse(compare(paths, output + output.replace('0001', '0004')))
        self.assertFalse(compare(paths, output.replace('cx=0002', 'cx=0000')))
        result = subprocess.CompletedProcess([], 0,
            'CAPPO setup executions=2, differences=0, fields={}\nLive entry steps compared=4\n')
        with patch('subprocess.run', return_value=result) as run:
            self.assertTrue(compare(paths, output))
            self.assertEqual(run.call_args.args[0][-6:],
                             ['--landing-chain', '--check-entry-steps', '--', '1', '2', '3'])
        result.returncode = 1
        with patch('subprocess.run', return_value=result):
            self.assertFalse(compare(paths, output))
        with patch('subprocess.run', side_effect=subprocess.TimeoutExpired('oracle', 120)):
            self.assertFalse(compare(paths, output))

    def test_static_comparison_requires_unique_handoff(self):
        self.assertEqual(COMPARE(['gm', 'cappo', 'helper'], ''),
                         'no unique handoff parameters')
        output = 'Landing parameters ax=0001 bx=0002 cx=0002 dx=0003\n'
        result = subprocess.CompletedProcess([], 0,
            'original waypoint reachable=False, native waypoint reachable=False, graph differences=0')
        with patch('subprocess.run', return_value=result) as run:
            self.assertEqual(COMPARE(['gm', 'cappo', 'helper'], output),
                             'original reachable=False, native reachable=False, graph differences=0, verifier exit=0')
            self.assertEqual(run.call_args.args[0][-4:], ['1', '2', '2', '3'])
            self.assertIn('--explain-connectivity', run.call_args.args[0])
        result.stdout += '\noriginal minimum blocked steps=2\nnative minimum blocked steps=2'
        with patch('subprocess.run', return_value=result):
            self.assertIn('original minimum blocked steps=2, native minimum blocked steps=2',
                          COMPARE(['gm', 'cappo', 'helper'], output))
        for status, expected in ((2, 'local comparison failed (verifier exit=2)'),
                                 (0, 'local comparison produced no connectivity result')):
            failed = subprocess.CompletedProcess([], status, 'private diagnostic output')
            with patch('subprocess.run', return_value=failed):
                self.assertEqual(COMPARE(['gm', 'cappo', 'helper'], output), expected)
        with patch('subprocess.run', side_effect=subprocess.TimeoutExpired('oracle', 120)):
            self.assertEqual(COMPARE(['gm', 'cappo', 'helper'], output),
                             'local comparison could not complete')

    def test_live_setup_failure_is_not_reported_as_static(self):
        result = subprocess.CompletedProcess([], 1,
            'Native live walk stopped at (21,20), tick 34, result 1\n'
            'Pending placement pass at ring offset 8 (reason=source marker)\n'
            'Native point 7 route audit: setup walk failed\n')
        output = io.StringIO()
        with patch.object(sys, 'argv', ['audit', 'game', 'data', '--route', '7',
                '--explain-setup', '--json']), patch('subprocess.run', return_value=result), \
             contextlib.redirect_stdout(output):
            self.assertEqual(AUDIT(), 1)
        summary = json.loads(output.getvalue())['seeds'][0]
        self.assertIn('live setup stopped at pending placement pass', summary['outcomes'])

    def test_recovery_controls_do_not_count_as_a_completed_walk(self):
        result = subprocess.CompletedProcess([], 1,
            'Pending placement pass at ring offset 8 (reason=source marker)\n'
            'Placement recovery controls: steps=2 committed=2 turns=0 checked=1\n'
            'Native point 112 route audit: setup walk failed\n')
        output = io.StringIO()
        with patch.object(sys, 'argv', ['audit', 'game', 'data', '--route', '112',
                '--explain-setup', '--json']), patch('subprocess.run', return_value=result), \
             contextlib.redirect_stdout(output):
            self.assertEqual(AUDIT(), 1)
        summary = json.loads(output.getvalue())['seeds'][0]
        self.assertEqual(summary['placement_recovery_controls']['112'],
                         {'steps': 2, 'committed': 2, 'turns': 0, 'checked': 1})
        self.assertEqual(summary['live_setup'], [])

    def test_live_placement_snapshot_is_retained(self):
        result = subprocess.CompletedProcess([], 1,
            'Native live walk stopped at (36,12), tick 60, result=1 transition_failed=0\n'
            'Native live placement snapshot: position=(36,12) source=105 state=0 '
            'flags=69 timer=255 raw=158 party=(36,12) record_high=0 target=30\n'
            'Native live event: placement=1 offset=8 reason=source marker group=0 boundary=0\n'
            'Native point 30 route audit: setup walk failed\n')
        output = io.StringIO()
        with patch.object(sys, 'argv', ['audit', 'game', 'data', '--route', '30',
                '--check-setup', '--explain-setup', '--json']), patch('subprocess.run', return_value=result), \
             contextlib.redirect_stdout(output):
            self.assertEqual(AUDIT(), 1)
        snapshot = json.loads(output.getvalue())['seeds'][0]['live_placement_snapshots']['30']
        self.assertEqual(snapshot['source'], 105)
        self.assertEqual(snapshot['target'], 30)
        self.assertEqual((snapshot['x'], snapshot['y']), (snapshot['party_x'], snapshot['party_y']))

    def test_json_retains_static_comparison_evidence(self):
        def run(command, **kwargs):
            return subprocess.CompletedProcess(command, 1,
                'Native point 7 setup walk: no static path (20 cells)\n'
                'Native point 7 route audit: static setup walk failed\n')

        evidence = ('original reachable=False, native reachable=False, '
                    'graph differences=0, verifier exit=0')
        output = io.StringIO()
        with patch.object(sys, 'argv', ['audit', 'game', 'data', '--route', '7',
                '--check-setup', '--compare-static-original', 'gm', 'cappo', 'helper',
                '--json']), patch('subprocess.run', side_effect=run), \
             patch.dict(AUDIT.__globals__, {'compare_static_original': lambda *_: evidence}), \
             contextlib.redirect_stdout(output):
            self.assertEqual(AUDIT(), 1)
        self.assertEqual(json.loads(output.getvalue())['seeds'][0]['static_comparisons'],
                         {'7': evidence})

    def test_json_retains_wait_evidence_without_private_output(self):
        result = subprocess.CompletedProcess([], 1,
            'Native point 7 setup walk: no static path (20 cells)\n'
            'Setup path after wait: ticks=101 available=0 length=0 result=1\n'
            'private diagnostic output\n')
        output = io.StringIO()
        with patch.object(sys, 'argv', ['audit', 'game', 'data', '--route', '7',
                '--explain-setup', '--json']), patch('subprocess.run', return_value=result), \
             contextlib.redirect_stdout(output):
            self.assertEqual(AUDIT(), 1)
        self.assertEqual(json.loads(output.getvalue())['seeds'][0]['setup_waits'],
                         {'7': {'ticks': 101, 'available': False, 'length': 0, 'result': 1}})
        self.assertNotIn('private diagnostic', output.getvalue())

    def test_json_retains_placement_context_only_for_explanation(self):
        result = subprocess.CompletedProcess([], 1,
            'Pending placement pass at ring offset 8 (reason=pending redraw)\n'
            'Placement context: x=44 y=11 source=105 flags=85 timer=255 cell=76\n'
            'Setup actor wait exhausted: x=45 y=11 goal_x=45 goal_y=11 '
            'code=160 flags=128 replans=257 tick=325 goal_wait=4096\n')
        output = io.StringIO()
        with patch.object(sys, 'argv', ['audit', 'game', 'data', '--route', '7',
                '--explain-setup', '--json']), patch('subprocess.run', return_value=result), \
             contextlib.redirect_stdout(output):
            self.assertEqual(AUDIT(), 1)
        context = json.loads(output.getvalue())['seeds'][0]['placement_contexts']['7']
        self.assertEqual(context, dict(x=44, y=11, source=105, flags=85, timer=255, cell=76))
        wait = json.loads(output.getvalue())['seeds'][0]['actor_waits']['7']
        self.assertEqual(wait, dict(x=45, y=11, goal_x=45, goal_y=11, code=160,
                                    flags=128, replans=257, tick=325, goal_wait=4096))

    def test_occupied_goal_is_reported_as_live_failure(self):
        result = subprocess.CompletedProcess([], 1,
            'Setup actor wait exhausted: x=45 y=11 goal_x=45 goal_y=11 '
            'code=160 flags=128 replans=257 tick=325\n'
            'Native point 7 route audit: static setup walk failed\n')
        output = io.StringIO()
        with patch.object(sys, 'argv', ['audit', 'game', 'data', '--route', '7',
                '--explain-setup', '--json']), patch('subprocess.run', return_value=result), \
             contextlib.redirect_stdout(output):
            self.assertEqual(AUDIT(), 1)
        outcomes = json.loads(output.getvalue())['seeds'][0]['outcomes']
        self.assertEqual(outcomes, {'live setup goal occupied': [7]})

    def test_wait_limit_reports_occupied_goal_without_explain_flag(self):
        result = subprocess.CompletedProcess([], 1,
            'Native setup goal remains occupied after 4096 ticks: goal=(45,11) party=(44,11)\n'
            'Native point 7 route audit: static setup walk failed\n')
        for explain in (False, True):
            output = io.StringIO()
            argv = ['audit', 'game', 'data', '--route', '7', '--check-setup', '--json']
            if explain:
                argv.append('--explain-setup')
            with patch.object(sys, 'argv', argv), patch('subprocess.run', return_value=result), \
                 contextlib.redirect_stdout(output):
                self.assertEqual(AUDIT(), 1)
            summary = json.loads(output.getvalue())['seeds'][0]
            self.assertEqual(summary['outcomes'], {'live setup goal occupied': [7]})
            if explain:
                self.assertEqual(summary['occupied_goals']['7'],
                                 dict(ticks=4096, goal_x=45, goal_y=11, party_x=44, party_y=11))
            else:
                self.assertNotIn('occupied_goals', summary)

    def test_occupied_goal_reports_motion_and_approach(self):
        result = subprocess.CompletedProcess([], 1,
            'Native setup goal remains occupied after 4096 ticks: goal=(60,21) party=(59,21)\n'
            'Setup blocker: group=16388 instance=0 bound=1 position=5436 counter=0 threshold=3\n'
            'Setup blocker motion: flags=25 direction=1 special=0 mobile=1\n'
            'Setup blocker approach: direction=1 target=76 iris_open=1 status=252\n')
        output = io.StringIO()
        with patch.object(sys, 'argv', ['audit', 'game', 'data', '--route', '12',
                                        '--explain-setup', '--json']), \
             patch('subprocess.run', return_value=result), contextlib.redirect_stdout(output):
            self.assertEqual(AUDIT(), 1)
        goal = json.loads(output.getvalue())['seeds'][0]['occupied_goals']['12']
        self.assertEqual(goal['motion'], dict(flags=25, direction=1, special=0, mobile=1))
        self.assertEqual(goal['approach'], dict(direction=1, target=76, iris_open=1, status=252))

    def test_verified_empty_surface_needs_no_walk_or_save(self):
        result = subprocess.CompletedProcess(
            [], 0, 'Native point 2 has no surface; landing rejection verified\n')
        output = io.StringIO()
        with patch.object(sys, 'argv', ['audit', 'game', 'data', '--route', '2',
                '--check-interior', '--check-every-step', '--json']), \
             patch('subprocess.run', return_value=result), contextlib.redirect_stdout(output):
            self.assertEqual(AUDIT(), 0)
        report = json.loads(output.getvalue())['seeds'][0]
        self.assertEqual(report['outcomes'], {'no landing marker': [2]})
        self.assertEqual(report['live_setup'], [])
        self.assertEqual(report['save_load'], [])

    def test_timeout_does_not_skip_later_routes(self):
        visited = []

        def run(command, **kwargs):
            index = int(command[-1])
            visited.append(index)
            if index == 1:
                raise subprocess.TimeoutExpired(command, 30)
            return subprocess.CompletedProcess(command, 1,
                f'Native point {index} route audit: no landing marker\n')

        output = io.StringIO()
        with patch.object(sys, 'argv', ['audit', 'game', 'data']), \
             patch('subprocess.run', side_effect=run), contextlib.redirect_stdout(output):
            self.assertEqual(AUDIT(), 2)
        self.assertEqual(visited, list(range(1, 151)))
        self.assertIn('audit timed out: 1 1', output.getvalue())
        self.assertIn('no landing marker: 149', output.getvalue())

    def test_route_timeout_is_configurable_and_validated(self):
        def run(command, **kwargs):
            self.assertEqual(kwargs['timeout'], 180)
            return subprocess.CompletedProcess(command, 1,
                'Native point 1 route audit: no landing marker\n')

        with patch.object(sys, 'argv', ['audit', 'game', 'data', '--route', '1',
                '--route-timeout', '180']), patch('subprocess.run', side_effect=run), \
             contextlib.redirect_stdout(io.StringIO()):
            self.assertEqual(AUDIT(), 0)
        for value in ('0', '3601'):
            with patch.object(sys, 'argv', ['audit', 'game', 'data', '--route-timeout', value]), \
                 contextlib.redirect_stderr(io.StringIO()):
                with self.assertRaises(SystemExit) as error:
                    AUDIT()
                self.assertEqual(error.exception.code, 2)

    def test_abnormal_exit_and_conflicting_success_are_failures(self):
        def run(command, **kwargs):
            index = int(command[-1])
            if index == 1:
                return subprocess.CompletedProcess(command, -11,
                    'Native point 1 route audit: no landing marker\n')
            if index == 2:
                return subprocess.CompletedProcess(command, 0,
                    'Native point 2 route audit: no landing marker\n')
            return subprocess.CompletedProcess(command, 1,
                f'Native point {index} route audit: no landing marker\n')

        output = io.StringIO()
        with patch.object(sys, 'argv', ['audit', 'game', 'data', '--route', '1',
                                        '--route', '2', '--route', '3']), \
             patch('subprocess.run', side_effect=run), contextlib.redirect_stdout(output):
            self.assertEqual(AUDIT(), 1)
        self.assertIn('audit process failed: 2 1, 2', output.getvalue())
        self.assertIn('no landing marker: 1', output.getvalue())

    def run_audit(self, check_saves, missing_save=False):
        directories = set()

        def run(command, **kwargs):
            index = int(command[-1])
            isolated = kwargs['env']['OPEN_CAPTIVE_SAVE_DIR']
            self.assertTrue(os.path.isdir(isolated))
            self.assertNotEqual(isolated, '/unused')
            directory = kwargs['env'].get('OPEN_CAPTIVE_ROUTE_CHECK_SAVE_DIR')
            if directory:
                self.assertTrue(os.path.isdir(directory))
                directories.add(directory)
            if index == 1:
                output = 'Native point 1 route check passed at (1,0)\n'
                if not missing_save:
                    output += 'Native point 1 save/load round trip passed\n'
                    output += 'Native point 1 flight checkpoint continuity verified\n'
                return subprocess.CompletedProcess(command, 0, output)
            if index == 2:
                return subprocess.CompletedProcess(command, 1,
                    'Native point 2 save/load round trip passed\n'
                    'Native point 2 route audit: landing has no immediate passage\n')
            return subprocess.CompletedProcess(command, 1,
                f'Native point {index} route audit: no landing marker\n')

        argv = ['audit', 'game', 'data'] + (['--check-saves'] if check_saves else [])
        output = io.StringIO()
        with patch.object(sys, 'argv', argv), patch('subprocess.run', side_effect=run), \
             patch.dict(os.environ, {'OPEN_CAPTIVE_ROUTE_CHECK_SAVE_DIR': '/unused',
                                     'OPEN_CAPTIVE_SAVE_DIR': '/unused'}), \
             contextlib.redirect_stdout(output):
            status = AUDIT()
        for directory in directories:
            self.assertFalse(os.path.exists(directory))
        return status, output.getvalue(), directories

    def test_isolated_save_checks_include_blocked_movement(self):
        status, output, directories = self.run_audit(True)
        self.assertEqual(status, 1)
        self.assertEqual(len(directories), 1)
        self.assertIn('Save/load verified: 2 1, 2', output)
        self.assertIn('landing has no immediate passage: 1 2', output)

    def test_missing_save_evidence_is_not_a_pass(self):
        status, output, _ = self.run_audit(True, missing_save=True)
        self.assertEqual(status, 1)
        self.assertIn('save/load not verified: 1 1', output)

    def test_missing_flight_checkpoint_evidence_is_not_a_pass(self):
        def run(command, **kwargs):
            index = int(command[-1])
            self.assertEqual(kwargs['env']['OPEN_CAPTIVE_FLIGHT_CHECKPOINT_ROUTE'], str(index))
            return subprocess.CompletedProcess(command, 0,
                f'Native point {index} save/load round trip passed\n'
                f'Native point {index} route check passed at (1,0)\n')

        output = io.StringIO()
        with patch.object(sys, 'argv', ['audit', 'game', 'data', '--route', '1',
                                         '--check-saves', '--json']), \
             patch('subprocess.run', side_effect=run), contextlib.redirect_stdout(output):
            self.assertEqual(AUDIT(), 1)
        outcomes = json.loads(output.getvalue())['seeds'][0]['outcomes']
        self.assertEqual(outcomes, {'flight checkpoint continuity not verified': [1]})

    def test_unreachable_setup_is_reported_even_when_process_fails(self):
        def run(command, **kwargs):
            index = int(command[-1])
            if index == 1:
                return subprocess.CompletedProcess(command, 1,
                    'Native point 1 setup walk: no static path (7 cells)\n'
                    'Native point 1 route audit: static setup walk failed\n')
            return subprocess.CompletedProcess(command, 1,
                f'Native point {index} route audit: no landing marker\n')

        output = io.StringIO()
        with patch.object(sys, 'argv', ['audit', 'game', 'data', '--check-setup']), \
             patch('subprocess.run', side_effect=run), contextlib.redirect_stdout(output):
            status = AUDIT()
        self.assertEqual(status, 1)
        self.assertIn('setup waypoint unreachable: 1 1', output.getvalue())
        self.assertIn('Live setup walks verified: 0', output.getvalue())

    def test_missing_setup_evidence_is_not_a_pass(self):
        def run(command, **kwargs):
            index = int(command[-1])
            if index == 1:
                return subprocess.CompletedProcess(command, 0, '')
            if index == 2:
                return subprocess.CompletedProcess(command, 0,
                    'Native point 2 setup walk: not applicable\n'
                    'Native point 2 route check passed at (1,0)\n')
            return subprocess.CompletedProcess(command, 1,
                f'Native point {index} route audit: no landing marker\n')

        output = io.StringIO()
        with patch.object(sys, 'argv', ['audit', 'game', 'data', '--check-setup']), \
             patch('subprocess.run', side_effect=run), contextlib.redirect_stdout(output):
            status = AUDIT()
        self.assertEqual(status, 1)
        self.assertIn('live setup walk not verified: 1 1', output.getvalue())
        self.assertIn('passed: 1 2', output.getvalue())

    def test_empty_success_is_not_a_completed_route(self):
        output = io.StringIO()
        with patch.object(sys, 'argv', ['audit', 'game', 'data', '--route', '1']), \
             patch('subprocess.run', return_value=subprocess.CompletedProcess([], 0, '')), \
             contextlib.redirect_stdout(output):
            self.assertEqual(AUDIT(), 1)
        self.assertIn('route completion not verified: 1 1', output.getvalue())

    def test_setup_walk_requires_interior_handoff(self):
        output = io.StringIO()
        lines = ('Native point 1 live setup walk verified (10 ticks, 0 replans)\n'
                 'Native point 1 route check passed at (1,0)\n')
        for verified in (False, True):
            evidence = lines + ('Native point 1 interior handoff verified\n'
                                'Native point 1 walking checkpoint verified\n' if verified else '')
            output = io.StringIO()
            with patch.object(sys, 'argv', ['audit', 'game', 'data', '--route', '1', '--check-setup']), \
                 patch('subprocess.run', return_value=subprocess.CompletedProcess([], 0, evidence)), \
                 contextlib.redirect_stdout(output):
                self.assertEqual(AUDIT(), 0 if verified else 1)
            if not verified:
                self.assertIn('interior handoff or save not verified', output.getvalue())

    def test_long_setup_requires_walking_checkpoint(self):
        evidence = ('Native point 1 live setup walk verified (10 ticks, 0 replans)\n'
                    'Native point 1 setup walk: handoff passed (5 steps, 1 openings)\n'
                    'Native point 1 interior handoff verified\n'
                    'Native point 1 route check passed at (1,0)\n')
        output = io.StringIO()
        with patch.object(sys, 'argv', ['audit', 'game', 'data', '--route', '1', '--check-setup']), \
             patch('subprocess.run', return_value=subprocess.CompletedProcess([], 0, evidence)), \
             contextlib.redirect_stdout(output):
            self.assertEqual(AUDIT(), 1)
        self.assertIn('walking checkpoint save not verified', output.getvalue())

    def test_interior_walk_requires_live_evidence(self):
        base = ('Native point 1 live setup walk verified (10 ticks, 0 replans)\n'
                'Native point 1 walking checkpoint verified\n'
                'Native point 1 interior handoff verified\n'
                'Native point 1 route check passed at (1,0)\n')
        for verified in (False, True):
            def run(command, **kwargs):
                self.assertEqual(kwargs['env']['OPEN_CAPTIVE_VERIFY_INTERIOR_WALK'], '1')
                self.assertEqual(kwargs['env']['OPEN_CAPTIVE_VERIFY_LIVE_WALK'], '1')
                evidence = base + ('Native point 1 interior walk verified (58 steps, 58 attempts)\n'
                                   if verified else '')
                return subprocess.CompletedProcess(command, 0, evidence)

            output = io.StringIO()
            with patch.object(sys, 'argv', ['audit', 'game', 'data', '--route', '1',
                                            '--check-interior', '--json']), \
                 patch('subprocess.run', side_effect=run), contextlib.redirect_stdout(output):
                self.assertEqual(AUDIT(), 0 if verified else 1)
            self.assertEqual(json.loads(output.getvalue())['seeds'][0]['live_interior'],
                             [1] if verified else [])

    def test_panel_only_landing_is_a_valid_passage(self):
        evidence = ('Native point 1 live setup walk verified (0 ticks, 0 replans)\n'
                    'Native point 1 setup walk: handoff passed (0 steps, 0 openings)\n'
                    'Native point 1 interior handoff verified\n'
                    'Native point 1 landing panel passage verified\n')
        with patch.object(sys, 'argv', ['audit', 'game', 'data', '--route', '1', '--check-setup']), \
             patch('subprocess.run', return_value=subprocess.CompletedProcess([], 0, evidence)), \
             contextlib.redirect_stdout(io.StringIO()):
            self.assertEqual(AUDIT(), 0)

    def test_handoff_comparison_requires_all_four_entry_steps(self):
        compare = AUDIT.__globals__['compare_handoff_original']
        output = 'Landing parameters ax=0006 bx=0043 cx=0002 dx=0000'
        summary = 'CAPPO setup executions=2, differences=0, fields={}\n'
        for steps, expected in (('', False), ('Live entry steps compared=4\n', True)):
            result = subprocess.CompletedProcess([], 0, summary + steps)
            with patch('subprocess.run', return_value=result) as run:
                self.assertEqual(compare(('gm', 'cappo', 'helper'), output), expected)
                self.assertIn('--check-entry-steps', run.call_args.args[0])
        with patch('subprocess.run') as run:
            self.assertFalse(compare(('gm', 'cappo', 'helper'), output + '\n' +
                output.replace('0006', '0007')))
            run.assert_not_called()

    def test_original_static_disconnection_remains_a_failed_audit(self):
        def run(command, **kwargs):
            index = int(command[-1])
            if index == 1:
                return subprocess.CompletedProcess(command, 1,
                    'Native point 1 setup walk: no static path (7 cells)\n'
                    'Native point 1 route audit: static setup walk failed\n')
            return subprocess.CompletedProcess(command, 1,
                f'Native point {index} route audit: no landing marker\n')

        output = io.StringIO()
        with patch.object(sys, 'argv', ['audit', 'game', 'data',
                                        '--compare-static-original', 'gm', 'cappo', 'helper']), \
             patch.dict(AUDIT.__globals__, compare_static_original=lambda *_:
                        'original reachable=False, native reachable=False, graph differences=0, verifier exit=0'), \
             patch('subprocess.run', side_effect=run), contextlib.redirect_stdout(output):
            self.assertEqual(AUDIT(), 1)
        self.assertIn('setup waypoint statically unreachable in original and native maps: 1 1',
                      output.getvalue())

    def test_static_comparison_with_blocked_step_details(self):
        evidence = ('Native point 1 setup walk: no static path (7 cells)\n'
                    'Native point 1 route audit: static setup walk failed\n')
        base = 'original reachable=False, native reachable=False, graph differences=0, verifier exit='
        for exit_code in (0, 1):
            output = io.StringIO()
            detail = base + str(exit_code) + ', original minimum blocked steps=2, native minimum blocked steps=2'
            with patch.object(sys, 'argv', ['audit', 'game', 'data', '--route', '1',
                                            '--compare-static-original', 'gm', 'cappo', 'helper']), \
                 patch.dict(AUDIT.__globals__, compare_static_original=lambda *_: detail), \
                 patch('subprocess.run', return_value=subprocess.CompletedProcess([], 1, evidence)), \
                 contextlib.redirect_stdout(output):
                self.assertEqual(AUDIT(), 1)
            expected = ('setup waypoint statically unreachable in original and native maps'
                        if exit_code == 0 else 'setup waypoint unreachable')
            self.assertIn(expected + ': 1 1', output.getvalue())

    def test_pending_placement_is_distinguished_from_unreachable_waypoint(self):
        def run(command, **kwargs):
            index = int(command[-1])
            if index == 1:
                return subprocess.CompletedProcess(command, 1,
                    'Native live walk stopped at (2,3), tick 4, result 1\n'
                    'Pending group offset=12 position=0302 boundary=38175 writes=1 special=0 action=0\n'
                    'Native point 1 route audit: static setup walk failed\n')
            return subprocess.CompletedProcess(command, 1,
                f'Native point {index} route audit: no landing marker\n')

        output = io.StringIO()
        with patch.object(sys, 'argv', ['audit', 'game', 'data', '--check-setup']), \
             patch('subprocess.run', side_effect=run), contextlib.redirect_stdout(output):
            self.assertEqual(AUDIT(), 1)
        self.assertIn('live setup stopped at pending placement: 1 1', output.getvalue())

    def test_pending_placement_pass_has_its_own_category(self):
        def run(command, **kwargs):
            index = int(command[-1])
            if index == 1:
                return subprocess.CompletedProcess(command, 1,
                    'Native live walk stopped at (2,3), tick 4, result 1\n'
                    'Pending placement pass at ring offset 16\n'
                    'Native point 1 route audit: static setup walk failed\n')
            return subprocess.CompletedProcess(command, 1,
                f'Native point {index} route audit: no landing marker\n')

        output = io.StringIO()
        with patch.object(sys, 'argv', ['audit', 'game', 'data', '--check-setup']), \
             patch('subprocess.run', side_effect=run), contextlib.redirect_stdout(output):
            self.assertEqual(AUDIT(), 1)
        self.assertIn('live setup stopped at pending placement pass: 1 1', output.getvalue())
        self.assertNotIn('live setup stopped at pending event:', output.getvalue())

    def test_explain_setup_reports_only_requested_boundaries(self):
        def run(command, **kwargs):
            index = int(command[-1])
            if index == 1:
                self.assertEqual(kwargs['env']['OPEN_CAPTIVE_VERIFY_SETUP_WALK'], '1')
                self.assertEqual(kwargs['env']['OPEN_CAPTIVE_TRACE_SETUP_WAIT'], '1')
                return subprocess.CompletedProcess(command, 1,
                    'Native point 1 setup walk: no static path (7 cells)\n'
                    'Setup path after wait: ticks=4 available=0 length=0 result=1\n'
                    'Native point 1 setup boundary: occupied=0 20=3\n'
                    'Native point 1 route audit: static setup walk failed\n')
            return subprocess.CompletedProcess(command, 1,
                f'Native point {index} route audit: no landing marker\n')

        output = io.StringIO()
        with patch.object(sys, 'argv', ['audit', 'game', 'data', '--explain-setup']), \
             patch('subprocess.run', side_effect=run), contextlib.redirect_stdout(output):
            self.assertEqual(AUDIT(), 1)
        self.assertIn('Native point 1 setup boundary: occupied=0 20=3', output.getvalue())
        self.assertIn('Route 1 Setup path after wait: ticks=4 available=0', output.getvalue())

    def test_return_requires_evidence(self):
        def run(command, **kwargs):
            index = int(command[-1])
            if index == 1:
                return subprocess.CompletedProcess(command, 0,
                    "Native point 1 live setup walk verified (2 ticks, 0 replans)\n"
                    "Native point 1 interior handoff verified\n"
                    "Native point 1 walking checkpoint verified\n"
                    "Native point 1 route check passed at (1,0)\n")
            return subprocess.CompletedProcess(command, 1,
                f"Native point {index} route audit: no landing marker\n")

        output = io.StringIO()
        with patch.object(sys, 'argv', ['audit', 'game', 'data', '--check-return']), \
             patch('subprocess.run', side_effect=run), contextlib.redirect_stdout(output):
            self.assertEqual(AUDIT(), 1)
        self.assertIn('live return not verified: 1 1', output.getvalue())

    def test_default_does_not_inherit_save_directory(self):
        status, output, directories = self.run_audit(False)
        self.assertEqual(status, 1)
        self.assertFalse(directories)
        self.assertNotIn('Save/load verified:', output)

    def test_json_reports_evidence_and_failures_without_raw_output(self):
        def run(command, **kwargs):
            route = int(command[4])
            if route == 1:
                return subprocess.CompletedProcess(command, 0,
                    'private diagnostic text\n'
                    'Native point 1 save/load round trip passed\n'
                    'Native point 1 flight checkpoint continuity verified\n'
                    'Native point 1 live setup walk verified (2 ticks, 0 replans)\n'
                    'Native point 1 interior handoff verified\n'
                    'Native point 1 walking checkpoint verified\n'
                    'Phase-three direct edge return verified\n'
                    'Native point 1 boundary recovery: passed\n'
                    'Native point 1 walked reentry simulated\n'
                    'Native point 1 route check passed at (1,0)\n')
            return subprocess.CompletedProcess(command, 1,
                'Native point 2 route audit: no landing marker\n')

        output = io.StringIO()
        argv = ['audit', 'game', 'data', '--route', '1', '--route', '2',
                '--seed', '7', '--check-saves', '--check-reentry', '--json']
        with patch.object(sys, 'argv', argv), patch('subprocess.run', side_effect=run), \
             contextlib.redirect_stdout(output):
            self.assertEqual(AUDIT(), 1)
        summary = json.loads(output.getvalue())['seeds'][0]
        self.assertEqual(summary['seed'], 7)
        self.assertEqual(summary['routes_checked'], 2)
        self.assertEqual(summary['outcomes'], {
            'walked reentry required a simulated clock': [1], 'no landing marker': [2]})
        for key in ('save_load', 'flight_checkpoints', 'live_setup', 'direct_return', 'boundary_recovery'):
            self.assertEqual(summary[key], [1])
        self.assertEqual(summary['live_return'], [])
        self.assertEqual(summary['reentry_checkpoints'], [])
        self.assertEqual(summary['simulated_reentry_clocks'], [1])
        self.assertNotIn('private diagnostic', output.getvalue())

    def test_reentry_check_rejects_missing_dispatch_evidence(self):
        result = subprocess.CompletedProcess([], 0,
            'Native point 1 live setup walk verified (2 ticks, 0 replans)\n'
            'Native point 1 interior handoff verified\n'
            'Native point 1 walking checkpoint verified\n'
            'Phase-three direct edge return verified\n'
            'Native point 1 boundary recovery: passed\n'
            'Native point 1 route check passed at (1,0)\n')
        output = io.StringIO()
        with patch.object(sys, 'argv', ['audit', 'game', 'data', '--route', '1',
                '--check-reentry', '--json']), patch('subprocess.run', return_value=result), \
             contextlib.redirect_stdout(output):
            self.assertEqual(AUDIT(), 1)
        summary = json.loads(output.getvalue())['seeds'][0]
        self.assertIn('walked reentry not verified', summary['outcomes'])
        self.assertEqual(summary['reentry_checkpoints'], [])

    def test_multiple_seeds_are_isolated_and_reported_in_order(self):
        directories = {}
        caches = set()

        def run(command, **kwargs):
            index = int(command[4])
            seed = int(command[6])
            directory = kwargs['env']['OPEN_CAPTIVE_SAVE_DIR']
            self.assertTrue(os.path.isdir(directory))
            cache = kwargs['env']['OPEN_CAPTIVE_CACHE_HOME']
            self.assertTrue(os.path.isdir(cache))
            caches.add(cache)
            directories[seed] = directory
            reason = 'landing has no immediate passage' if seed == 7 and index == 1 else 'no landing marker'
            return subprocess.CompletedProcess(command, 1, f'Native point {index} route audit: {reason}\n')

        output = io.StringIO()
        argv = ['audit', 'game', 'data', '--seed', '8', '--seed', '7', '--jobs', '2']
        with patch.object(sys, 'argv', argv), patch('subprocess.run', side_effect=run), \
             contextlib.redirect_stdout(output):
            self.assertEqual(AUDIT(), 1)
        self.assertNotEqual(directories[7], directories[8])
        self.assertEqual(len(caches), 1)
        self.assertTrue(all(not os.path.exists(path) for path in caches))
        self.assertTrue(all(not os.path.exists(path) for path in directories.values()))
        self.assertLess(output.getvalue().index('Navigation seed: 8'),
                        output.getvalue().index('Navigation seed: 7'))


if __name__ == '__main__':
    unittest.main()
