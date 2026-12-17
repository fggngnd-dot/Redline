# Headless checks (no window needed): build and run RedlinePhysicsChecks.
add_executable(RedlinePhysicsChecks PhysicsChecks.cpp)
target_link_libraries(RedlinePhysicsChecks PRIVATE Redline::Engine)

# Driving tests: every car model on a flat test track (0-100, top speed, brakes, grip, crashes).
add_executable(RedlineDrivingChecks DrivingChecks.cpp ../game/src/CarModels.cpp ../game/src/CarModels.h)
target_link_libraries(RedlineDrivingChecks PRIVATE Redline::Engine)

# Traffic and pedestrians on the real island: cars keep to their lanes and stop
# at red lights, people walk and cross, panic spreads, witnesses call the police.
add_executable(RedlineTrafficChecks TrafficChecks.cpp)
target_link_libraries(RedlineTrafficChecks PRIVATE RedlineGame)

# Emergency services: car fire -> fire engine, collapse -> ambulance to hospital,
# shooting -> police and an ambulance staging back, a suspect who gets away.
add_executable(RedlineServicesChecks ServicesChecks.cpp)
target_link_libraries(RedlineServicesChecks PRIVATE RedlineGame)

# Wildlife and hunting in the wild country: animals spawn on land, herds flee,
# a rifle shot kills, skinning makes a pelt, the store buys and sells, and the
# legendary bear turns up by its den.
add_executable(RedlineWildlifeChecks WildlifeChecks.cpp)
target_link_libraries(RedlineWildlifeChecks PRIVATE RedlineGame)

# The player's body: cores, habits and withdrawal, injuries healing, sickness,
# fitness and weight, the experimental vial, saving.
add_executable(RedlineBodyChecks BodyChecks.cpp)
target_link_libraries(RedlineBodyChecks PRIVATE RedlineGame)

# Stealth and the power grid: substations placed, blackouts and repair crews,
# transformers shot out, the Blackout Sequence, detection meters that fill
# gradually (day vs night, behind, hidden), curious civilians.
add_executable(RedlineStealthChecks StealthChecks.cpp)
target_link_libraries(RedlineStealthChecks PRIVATE RedlineGame)
