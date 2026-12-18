# Motion capture tools

Offline tools that turn CMU motion capture (BVH) into the game's `.rmc` clips in `assets/motion/`.
The game only reads the `.rmc` files, so none of this is needed to build or run Redline.

- `bvh.py`: BVH reader and forward kinematics.
- `retarget.py`: retargets a BVH take to the 14-bone game rig, cuts seamless walk/run cycles at left heel strike,
  measures speed and stride, writes `.rmc` (format at the top of the file).
- `clips.py`: the clip list (CMU take, frame range, mode). Rebuild with `python3 tools/mocap/retarget.py <cmu-bvh-root> assets/motion [clip names]`.
- `preview.py`: stick-figure filmstrips of a clip for checking by eye.
- `plot_ragdoll.py`: filmstrip of an active ragdoll run dumped by `RedlineMotionChecks --dump DIR`.

BVH source: https://github.com/meshula/cmu-mocap (CMU Graphics Lab Motion Capture Database; see assets/CREDITS.md).
