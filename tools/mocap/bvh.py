"""Minimal BVH reader with forward kinematics (numpy only)."""
import numpy as np


class Joint:
    def __init__(self, name, parent):
        self.name = name
        self.parent = parent
        self.offset = np.zeros(3)
        self.channels = []
        self.children = []
        self.end = None


def _rot(axis, deg):
    a = np.radians(deg)
    c, s = np.cos(a), np.sin(a)
    n = a.shape[0]
    m = np.zeros((n, 3, 3))
    if axis == 'X':
        m[:, 0, 0] = 1; m[:, 1, 1] = c; m[:, 1, 2] = -s; m[:, 2, 1] = s; m[:, 2, 2] = c
    elif axis == 'Y':
        m[:, 1, 1] = 1; m[:, 0, 0] = c; m[:, 0, 2] = s; m[:, 2, 0] = -s; m[:, 2, 2] = c
    else:
        m[:, 2, 2] = 1; m[:, 0, 0] = c; m[:, 0, 1] = -s; m[:, 1, 0] = s; m[:, 1, 1] = c
    return m


class BVH:
    def __init__(self, path):
        tokens = open(path).read().split()
        self.joints = []
        self.index = {}
        i = 0
        stack = []
        while tokens[i] != 'MOTION':
            t = tokens[i]
            if t in ('ROOT', 'JOINT'):
                j = Joint(tokens[i + 1], stack[-1] if stack else None)
                if j.parent is not None:
                    j.parent.children.append(j)
                self.index[j.name] = len(self.joints)
                self.joints.append(j)
                stack.append(j)
                i += 2
            elif t == 'End':
                # End Site { OFFSET x y z }
                stack[-1].end = np.array([float(x) for x in tokens[i + 4:i + 7]])
                i += 8
            elif t == 'OFFSET':
                stack[-1].offset = np.array([float(x) for x in tokens[i + 1:i + 4]])
                i += 4
            elif t == 'CHANNELS':
                n = int(tokens[i + 1])
                stack[-1].channels = tokens[i + 2:i + 2 + n]
                i += 2 + n
            elif t == '}':
                stack.pop()
                i += 1
            else:
                i += 1
        i += 1
        assert tokens[i] == 'Frames:'
        self.frames = int(tokens[i + 1])
        self.frame_time = float(tokens[i + 4])
        data = np.array([float(x) for x in tokens[i + 5:]])
        nch = sum(len(j.channels) for j in self.joints)
        self.data = data[: self.frames * nch].reshape(self.frames, nch)
        self.parent_index = [self.index[j.parent.name] if j.parent else -1 for j in self.joints]

    def fk(self):
        """World rotations (F,J,3,3) and positions (F,J,3) for every frame."""
        F = self.frames
        J = len(self.joints)
        R = np.zeros((F, J, 3, 3))
        P = np.zeros((F, J, 3))
        col = 0
        for ji, j in enumerate(self.joints):
            local = np.tile(np.eye(3), (F, 1, 1))
            pos = np.tile(j.offset, (F, 1))
            for ch in j.channels:
                v = self.data[:, col]
                col += 1
                if ch.endswith('position'):
                    pos = pos.copy()
                    pos[:, 'XYZ'.index(ch[0])] = v + (0 if j.parent else 0)
                else:
                    local = local @ _rot(ch[0], v)
            p = self.parent_index[ji]
            if p < 0:
                R[:, ji] = local
                P[:, ji] = pos
            else:
                R[:, ji] = R[:, p] @ local
                P[:, ji] = P[:, p] + np.einsum('fij,j->fi', R[:, p], j.offset)
        return R, P
