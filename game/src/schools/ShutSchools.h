#pragma once
// The shut schools and the scrapyards.
//
// Redline has no children (vvslov's rule), and the city's story says why the schools stand
// empty: the school money went missing, the families with kids moved away, and the city never
// sold the buildings. So every grade and high school on the map is still there, shut for good:
// plywood over the ground floor windows, broken glass above, chains through the door handles,
// faded letters, weeds through the asphalt, no one inside and no lights at night. The
// children's museum is shut the same way. The yard where a school's playground stood is a
// fenced empty lot with a city notice on it. The school buses went to the scrapyards, where
// they rust in rows beside the crushed cars; one or two were dumped behind a school.
//
// Colleges and universities are not here: they are open (life/Census: students 18 to 22).
//
// Each site is a plot of a block's lots (World::schoolSites / scrapSites), drawn by
// SchoolsView in its own frame: x along the street, z back from it, +z toward the street,
// y = 0 on the sidewalk's top.

#include "World.h"

#include <glm/mat3x3.hpp>
#include <redline/Mesh.h>
#include <redline/MeshBuilder.h>
#include <string>
#include <vector>

namespace sandbox::schools {

// The site's frame (as fuel/Forecourt.h's).
glm::mat3 siteRotation(float yaw);
glm::vec3 siteToWorld(const World& world, glm::vec2 centre, float yaw, const glm::vec3& local);
float siteGround(const World& world);

// Monday (0) to Friday (4): the days a school's day would have started and ended. (Weekday as
// city/CityServices counts it: 0 = Monday.)
inline bool schoolDay(int weekday) { return weekday >= 0 && weekday < 5; }

// The drop-off lane on the main school's grounds where a bus can stand clear of everything and
// drive straight out to the street: its middle (world x, z) and the yaw of a bus parked in it nose
// out (0 = +Z, as people's yaw). False if the site has no lane (every school but the main one).
bool busBay(const World& world, const SchoolSite& site, glm::vec2& centre, float& yaw);

// The name on a school's or a scrapyard's sign (as registered in Signs.cpp).
std::string signNameFor(const std::string& siteName);

// Builds a shut school (or the museum). far: the simple shape seen from a distance.
redline::MeshData buildSchool(const SchoolSite& site, bool far);
// Builds a scrapyard.
redline::MeshData buildScrapyard(const ScrapSite& site, bool far);

// The solid parts, in the site's frame, for the chunk colliders.
void schoolColliders(const SchoolSite& site, std::vector<redline::Bounds>& out);
void scrapColliders(const ScrapSite& site, std::vector<redline::Bounds>& out);

// A school bus left to rust, in its own frame (nose toward +z, standing on y = 0): the yellow
// gone to chalk and rust, the glass gone, its tyres flat or gone. rust 0..1; onSide lays it over.
void busWreck(redline::MeshBuilder& mb, float rust, uint64_t seed, bool far);
// Its collider, in its own frame.
redline::Bounds busWreckBounds();

// What people going by a shut school say now and then (the city's story, used lightly).
const std::vector<const char*>& passingLines();

} // namespace sandbox::schools
