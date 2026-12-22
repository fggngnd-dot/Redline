"""The list of vehicles: name -> (function(cache folder) -> Veh, extra paint schemes)."""
VEHICLES = {}


def vehicle(name, variants=()):
    def wrap(fn):
        VEHICLES[name] = (fn, tuple(variants))
        return fn
    return wrap
