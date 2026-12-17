# Headless checks (no window needed): build and run RedlinePhysicsChecks.
add_executable(RedlinePhysicsChecks PhysicsChecks.cpp)
target_link_libraries(RedlinePhysicsChecks PRIVATE Redline::Engine)
