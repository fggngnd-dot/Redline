"""The clips Redline takes from the CMU motion capture database.

(name, cmu file, start s, end s (0 = to the end), mode[, options])
mode: cycle = a seamless walk/run loop cut at two left-foot strikes;
      mm    = like move, with a root that follows the hips more closely
              (0.4 s smoothing: stops and turns stay sharp for motion matching);
      loop  = an idle that loops in place; move = keeps its root motion;
      fixed = root and heading from the last frame (getting up);
      first = root and heading from the first frame (standing up from a seat);
      still = in place, no root motion.
options: mirror (left <-> right), pin (take the slow wander out of a standing
         take so a looping activity stays on its spot).
"""
P = {'pin': True}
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
    # --- Everyday life (ambient activities: motion/Activities.cpp) ---
    # Sitting (on a stepstool / chair; the game lifts or lowers the pelvis to the seat).
    ('sit_down', '13_04', 2.0, 4.6, 'fixed'),
    ('sit_idle', '13_04', 4.6, 8.3, 'loop', P),
    ('sit_chin', '13_04', 13.0, 18.2, 'loop', P),
    ('sit_cross', '14_30', 16.0, 21.0, 'loop', P),
    ('sit_fidget', '13_05', 4.5, 10.2, 'loop', P),
    ('sit_talk', '86_15', 13.5, 32.5, 'loop', P),
    ('sit_stand', '13_04', 8.2, 9.7, 'first'),
    ('sit_ground', '82_05', 1.0, 18.5, 'loop', P),
    # Phones.
    ('phone_text', '79_80', 2.0, 7.6, 'loop', P),
    ('phone_dial', '79_37', 1.0, 5.0, 'loop', P),
    ('phone_call', '80_25', 3.0, 8.6, 'loop', P),
    # Drinking, eating, smoking.
    ('drink_coffee', '79_41', 1.0, 9.2, 'loop', P),
    ('drink_coffee_b', '137_26', 7.0, 13.1, 'loop', P),
    ('drink_soda', '13_09', 0.2, 9.2, 'loop', P),
    ('drink_bottle', '80_40', 2.0, 7.6, 'loop', P),
    ('drink_beer', '79_33', 0.8, 4.8, 'loop', P),
    ('eat_sandwich', '79_15', 1.0, 7.3, 'loop', P),
    ('eat', '80_24', 1.0, 14.9, 'loop', P),
    ('smoke', '80_28', 2.0, 10.2, 'loop', P),
    # Talking, arguing, laughing, waiting about.
    ('talk_b', '18_08', 1.5, 17.4, 'loop', P),
    ('talk_c', '19_08', 1.0, 17.4, 'loop', P),
    ('argue', '80_48', 1.0, 9.6, 'loop', P),
    ('argue_b', '19_10', 5.5, 12.5, 'loop', P),
    ('laugh', '80_44', 1.0, 7.8, 'loop', P),
    ('laugh_b', '79_70', 1.0, 6.4, 'loop', P),
    ('wave', '141_16', 0, 0, 'still'),
    ('stretch_yawn', '143_30', 0, 0, 'still'),
    ('stretch', '42_01', 1.0, 9.5, 'loop', P),
    ('exercise', '14_06', 1.0, 9.0, 'loop', P),
    ('wait_teen', '137_19', 1.0, 44.0, 'loop', P),
    ('wait_lady', '137_23', 1.0, 37.5, 'loop', P),
    ('wait_strong', '137_41', 1.0, 43.0, 'loop', P),
    ('wait_bus_b', '40_11', 1.0, 50.0, 'loop', P),
    # Working.
    ('sweep', '13_23', 2.0, 22.0, 'loop', P),
    ('mop', '14_13', 2.0, 26.5, 'loop', P),
    ('wash_window', '13_20', 2.6, 8.2, 'loop', P),
    ('rake', '80_34', 3.0, 16.0, 'loop', P),
    ('hammer', '62_07', 2.6, 7.6, 'loop', P),
    ('direct_traffic', '13_26', 1.0, 17.0, 'loop', P),
    # Street performers and play.
    ('violin', '79_17', 1.6, 6.7, 'loop', P),
    ('drums', '80_13', 1.6, 8.5, 'loop', P),
    ('dance_twist', '141_12', 0.3, 4.7, 'loop', P),
    ('dance_charleston', '93_05', 0.2, 4.6, 'loop', P),
    ('frisbee', '79_92', 1.0, 5.3, 'loop', P),
    ('catch_throw', '33_01', 0.5, 6.5, 'loop', P),
    # Walking styles and walking with something.
    ('walk_cool', '142_04', 3.0, 8.0, 'cycle'),
    ('walk_sad', '142_05', 3.0, 14.0, 'cycle'),
    ('walk_relaxed', '142_13', 3.0, 9.0, 'cycle'),
    ('walk_happy', '142_08', 3.5, 6.5, 'cycle'),
    ('walk_confident', '82_09', 6.8, 10.8, 'cycle'),
    ('walk_talk', '138_13', 0, 0, 'cycle'),
    ('walk_carry', '113_26', 2.0, 9.0, 'cycle'),
    ('walk_suitcase', '70_01', 2.8, 6.0, 'cycle'),
]


# --- Motion matching database (motion/Matching.cpp) ---
# Whole unstructured takes with their root motion: starts, stops, veers,
# 90-degree and in-place turns, turning round, backwards and sideways steps,
# jogs and runs. Each is also used mirrored (left <-> right), so turns come
# both ways. The matcher searches every frame of these for the one that best
# continues the current pose toward where the player or person wants to go.
MATCHING = [
    ('walk_veer_l', '16_11'), ('walk_veer_r', '16_13'), ('walk_turn90_l', '16_17'), ('walk_turn90_r', '16_19'),
    ('walk_turn90_lb', '16_27'), ('walk_turn90_rb', '16_29'), ('walk_stop', '16_33'), ('walk_stop_b', '16_34'),
    ('walk_long', '16_15'), ('walk_plain', '35_01'), ('walk_brisk', '08_05'),
    ('jog_a', '16_35'), ('jog_b', '16_36'), ('jog_veer_l', '16_37'), ('jog_veer_r', '16_39'),
    ('jog_turn90_l', '16_41'), ('jog_turn90_r', '16_43'), ('jog_stop', '16_08'), ('jog_stop_b', '16_57'),
    ('jog_c', '35_17'), ('run_a', '16_46'), ('run_veer_l', '16_48'), ('run_veer_r', '16_49'),
    ('run_turn90_l', '16_51'), ('run_turn90_r', '16_53'), ('run_circle', '38_03'),
    ('walk_turns', '69_06'), ('walk_turns_both', '69_12'), ('walk_turn_in_place', '69_13'),
    ('turn_in_place', '69_16'), ('turn_in_place_b', '69_18'), ('walk_right90', '69_20'), ('walk_left90', '69_24'),
    ('walk_smooth_r', '69_28'), ('walk_smooth_l', '69_31'), ('walk_back_turn', '69_34'), ('walk_side_turn', '69_42'),
    ('walk_side_turn_b', '69_48'), ('walk_side_back', '69_50'), ('walk_turn_round', '36_02'),
    ('walk_frequent_turns', '38_04'), ('walk_obstacles', '35_27'),
    ('stand', '82_08'),
    # Starts and stops at every pace, figure eights, right-angle turns, side steps.
    ('jog_start', '104_06'), ('jog_start_b', '104_08'), ('jog_halt', '104_09'), ('jog_halt_b', '104_10'),
    ('walk_start', '104_14'), ('walk_casual', '104_19'), ('walk_eights', '104_22'), ('walk_right_angles', '104_27'),
    ('walk_slow_b', '104_35'), ('walk_slow_right_angles', '104_39'), ('run_start', '104_53'), ('run_start_b', '104_54'),
    ('run_halt', '104_56'), ('run_halt_b', '104_57'), ('walk_to_run', '127_04'), ('run_quick_stop', '127_05'),
    ('run_side_step_l', '127_13'), ('run_side_step_r', '127_14'), ('run_turn_l', '127_15'), ('run_turn_r', '127_16'),
    ('run_stop_run', '127_17'), ('run_quick_stop_run', '127_19'),
]
for _name, _file in MATCHING:
    CLIPS.append(('mm_' + _name, _file, 0, 0, 'mm'))
    CLIPS.append(('mm_' + _name + '_m', _file, 0, 0, 'mm', {'mirror': True}))
