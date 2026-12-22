"""The kit's list: texture sets (each a function that returns its nodes) and the
numbers the game needs about them."""

SETS = {}  # set name -> function(cache folder) -> {node name: parts}
META = {}  # node name -> extra facts for fathom_kit.json


def propset(name):
    def wrap(fn):
        SETS[name] = fn
        return fn
    return wrap


def meta(node, **facts):
    META.setdefault(node, {}).update(facts)
