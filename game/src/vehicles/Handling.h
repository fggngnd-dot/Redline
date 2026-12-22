#pragma once
// The handling file (assets/handling/handling.txt): every car's engine,
// gearbox, brakes, springs, grip, drag and tyres as plain text, so a car can
// be tuned without rebuilding the game. Like a handling.meta, but readable:
//
//     [tyre street]
//     longitudinal = 0:0  0.08:1.15  0.25:1.05  1:0.95   # slip ratio : grip
//     lateral      = 0:0  5:1.12  12:1  30:0.82  90:0.75 # slip angle (degrees) : grip
//
//     [car Hoshida Camree]
//     tyre = street
//     mass = 1560
//     engine_torque = 250
//     gears = 3.3 2.1 1.45 1.1 0.87 0.69
//     ...
//
// A key left out keeps the value built into CarModels.cpp. The game watches
// the file while it runs: save it and every car (parked, in traffic, yours)
// takes the new numbers within a second (Vehicle::retune; mass, size and
// drive layout apply to cars spawned after the change).

#include "../CarModels.h"

#include <string>
#include <vector>

namespace sandbox {

// Gives each model the curves of its built-in tyre (CarModelData::tyre).
void fitBuiltInTyres(std::vector<CarModelData>& models);

// Applies `text` to the models (named "Make Model", as in carCatalogue()).
// Returns false if nothing could be read; `report` lists unknown cars, keys
// and bad values, one per line (empty if all went well).
bool applyHandling(const std::string& text, std::vector<CarModelData>& models, std::string* report = nullptr);

// The handling file for these models, every key written out (what the
// shipped file was made from: `RedlineSandbox --write-handling FILE`).
std::string writeHandling(const std::vector<CarModelData>& models);

// The file the game reads: the repository's copy when the game runs from a
// build of a local clone (edit it and the change is kept by git), else the
// copy next to the game. Empty if neither exists.
std::string handlingPath();

// Watches the handling file: true (once) after it changes on disk.
class HandlingWatch {
public:
    explicit HandlingWatch(std::string path);
    bool changed(double now); // checks the file's time at most once a second
    const std::string& path() const { return m_path; }

private:
    std::string m_path;
    long long m_stamp = 0;
    double m_lastCheck = -1.0;
};

} // namespace sandbox
