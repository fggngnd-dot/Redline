# Bay by Bay: a small solo tidy-up game on the Redline engine. It takes the vehicles (catalogue, packs,
# wheels, handling) from RedlineGame and nothing else of the crime game.
file(GLOB _bay CONFIGURE_DEPENDS src/*.cpp src/*.h)
add_executable(BayByBay ${_bay})
target_link_libraries(BayByBay PRIVATE Redline::Engine RedlineGame)
target_compile_definitions(BayByBay PRIVATE _CRT_SECURE_NO_WARNINGS)
if(MSVC)
    target_compile_options(BayByBay PRIVATE /W4 /permissive- /utf-8)
else()
    target_compile_options(BayByBay PRIVATE -Wall -Wextra)
endif()
if(MSVC) # no black console window behind the game
    target_link_options(BayByBay PRIVATE /SUBSYSTEM:WINDOWS /ENTRY:mainCRTStartup)
endif()
