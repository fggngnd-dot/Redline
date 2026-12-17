"""The clips Redline takes from the CMU motion capture database.

(name, cmu file, start s, end s (0 = to the end), mode[, options])
mode: cycle = a seamless walk/run loop cut at two left-foot strikes;
      loop  = an idle that loops in place; move = keeps its root motion;
      fixed = root and heading from the last frame (getting up);
      still = in place, no root motion.
"""
CLIPS = [
    # --- Locomotion cycles ---
    ('walk_slow', '132_45', 0, 0, 'cycle'),
    ('walk', '35_01', 0, 0, 'cycle'),
    ('walk_b', '16_15', 0, 0, 'cycle'),
    ('walk_brisk', '08_05', 0, 0, 'cycle'),
    ('jog', '35_17', 0, 0, 'cycle'),
    ('jog_b', '35_24', 0, 0, 'cycle'),
    ('run', '16_46', 0, 0, 'cycle'),
    ('sprint', '143_01', 0, 0, 'cycle'),
    ('walk_crouch', '136_09', 0, 0, 'cycle'),
    ('walk_sneak', '139_29', 0, 0, 'cycle'),
    ('walk_hurt_leg', '91_24', 0, 0, 'cycle'),
    ('walk_hurt_leg_m', '91_24', 0, 0, 'cycle', {'mirror': True}),
    ('walk_hurt_belly', '91_26', 0, 0, 'cycle'),
    ('walk_drunk', '137_16', 0, 0, 'cycle'),
    ('walk_scared', '142_16', 0, 0, 'cycle'),
    ('walk_old', '137_33', 0, 0, 'cycle'),
    ('walk_lady', '137_24', 0, 0, 'cycle'),
    ('walk_heavy', '17_08', 0, 0, 'cycle'),
    # --- Standing about ---
    # (Idles must stand upright: the active ragdoll balances on them. 140_06/07
    # and 139_01 lean 30-70 degrees for most of the take, so they're out.)
    ('idle', '113_21', 0, 11.4, 'loop'),
    ('idle_b', '111_28', 4.9, 15.9, 'loop'),
    ('idle_still', '82_08', 0.2, 9.0, 'loop'),
    ('idle_wait_b', '137_28', 18.2, 23.0, 'loop'),
    ('idle_wait', '141_20', 0, 0, 'loop'),
    ('idle_shift', '139_02', 0, 0, 'loop'),
    ('idle_bus', '40_10', 3.0, 20.0, 'loop'),
    ('talk', '138_11', 0, 0, 'loop'),
    ('shrug', '141_21', 0, 0, 'still'),
    ('phone_answer', '79_36', 0, 0, 'still'),
    # --- Getting up (trimmed from lying still to standing) ---
    ('getup_back', '140_08', 2.0, 5.8, 'fixed'),
    ('getup_back_b', '140_09', 1.5, 5.2, 'fixed'),
    ('getup_back_c', '139_18', 2.5, 5.2, 'fixed'),
    ('getup_front', '140_01', 1.4, 5.0, 'fixed'),
    ('getup_front_b', '140_02', 1.8, 5.6, 'fixed'),
    ('getup_front_c', '139_16', 1.3, 4.2, 'fixed'),
    ('getup_side', '140_03', 2.6, 6.4, 'fixed'),
    ('getup_side_b', '140_04', 3.8, 7.2, 'fixed'),
]
