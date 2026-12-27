"""Offline, directed NAV5 infantry environment. No engine or process access."""
import heapq
import math
import operator

import numpy as np


class NavigationEnv:
    """One agent on the grid. Actions 0..7 index the outgoing NAV5 links.

    reset() returns (node, info); step() returns the usual five values.
    A missing or temporarily closed edge cannot be crossed. The environment
    models static connectivity and a soft cost, not live collision or gunfire.
    """
    def __init__(self, grid, risk=None, penalty=3.0):
        self.grid = grid
        n = len(grid.xyz)
        self.links = np.asarray(grid.neighbors)
        if (not n or grid.xyz.shape != (n, 3) or not np.isfinite(grid.xyz).all() or
                self.links.shape != (n, 8) or self.links.dtype.kind != 'i' or
                self.links.min() < -1 or self.links.max() >= n):
            raise ValueError("Invalid grid or neighbor index")
        risk = np.zeros(n) if risk is None else np.asarray(risk, float)
        if (risk.shape != (n,) or not np.isfinite(risk).all() or
                risk.min() < 0 or risk.max() > 1 or not 0 <= penalty < np.inf):
            raise ValueError("Expected one probability per node and a non-negative penalty")
        self.risk = risk
        self.penalty = penalty
        # A unit of penalty multiplies the cost per metre. Even the highest
        # estimated risk leaves a passage usable if it is the sole route.
        self.cost = 1 + penalty * risk
        self.closed = set()
        self.done = True

    def _node(self, value):
        node = operator.index(value)
        if not 0 <= node < len(self.links):
            raise ValueError("Node outside this map")
        return node

    def actions(self, node):
        node = self._node(node)
        return np.array([v >= 0 and (node, v) not in self.closed for v in self.links[node]])

    def _info(self):
        return dict(goal=self.goal, mask=self.actions(self.node), steps=self.steps,
                    reached=self.node == self.goal)

    def reset(self, start, goal, *, limit=256, closed=()):
        """Use compact node ids. Closures are directed (source, target) pairs."""
        if operator.index(limit) < 1:
            raise ValueError("Invalid step limit")
        self.node, self.goal = self._node(start), self._node(goal)
        self.closed = {(self._node(u), self._node(v)) for u, v in closed}
        self.limit, self.steps = limit, 0
        self.done = self.node == self.goal
        self.visited = {self.node}
        return self.node, self._info()

    def step(self, action):
        if self.done:
            raise RuntimeError("Reset the episode first")
        action = operator.index(action)
        if not 0 <= action < 8:
            raise ValueError("Action must be in 0..7")
        u = self.node
        v = int(self.links[u, action])
        blocked = v < 0 or (u, v) in self.closed
        revisit = False
        metres = 0.0
        if blocked:
            reward = -2 * float(self.grid.step)
        else:
            metres = math.dist(self.grid.xyz[u], self.grid.xyz[v])
            revisit = v in self.visited
            reward = -metres * self.cost[v] - revisit * self.grid.step
            self.node = v
            self.visited.add(v)
        self.steps += 1
        reached = self.node == self.goal
        truncated = not reached and self.steps >= self.limit
        self.done = reached or truncated
        info = self._info()
        info.update(blocked=blocked, revisit=revisit, metres=metres)
        return self.node, float(reward + 20 * reached), reached, truncated, info

    def plan(self, start, goal, *, baseline=False, max_expansions=12000):
        """Bounded A*. Baseline is shortest 3D distance on the same grid.

        Return [] on disconnection or a budget miss. Euclidean distance stays
        admissible because the risk multiplier is always >= 1.
        """
        start, goal = self._node(start), self._node(goal)
        xyz = self.grid.xyz
        pending = [(0.0, 0.0, start)]
        best = {start: 0.0}
        parent = {}
        while pending and max_expansions > 0:
            _, cost, u = heapq.heappop(pending)
            if cost > best[u]:
                continue
            if u == goal:
                route = [u]
                while u != start:
                    u = parent[u]
                    route.append(u)
                return route[::-1]
            max_expansions -= 1
            for v in self.links[u].tolist():
                if v < 0 or (u, v) in self.closed:
                    continue
                length = math.dist(xyz[u], xyz[v])
                trial = cost + (length if baseline else length * self.cost[v])
                if trial < best.get(v, math.inf):
                    best[v], parent[v] = trial, u
                    heapq.heappush(pending, (trial + math.dist(xyz[v], xyz[goal]), trial, v))
        return []

    def replay(self, route):
        """Replay a complete route, rejecting jumps, closed edges and loops."""
        if len(route) < 2:
            raise ValueError("Need at least one edge")
        self.reset(route[0], route[-1], limit=len(route)-1, closed=self.closed)
        total = length = 0.0
        for v in route[1:]:
            choices = np.flatnonzero(self.links[self.node] == self._node(v))
            if not len(choices) or self.done:
                raise ValueError("Invalid route")
            _, reward, _, _, info = self.step(int(choices[0]))
            if info['blocked'] or info['revisit']:
                raise ValueError("Closed or repeated edge")
            total += reward
            length += info['metres']
        return dict(metres=round(length, 3), reward=round(total, 3))


# A tiny goal-conditioned actor, separate from planning. Neither a route
# oracle nor the next recorded position is part of the observation.
ACTION_FEATURES = ('progress', 'vertical_progress', 'revisit', 'risk', 'exits', 'continuity')


def decisions(env, forecast, previous):
    """Ego-centric features for each legal action. No labels are visible."""
    actions = np.flatnonzero(env.actions(env.node))
    xyz = env.grid.xyz
    pos, goal = xyz[env.node], xyz[env.goal]
    adjacent = env.links[env.node, actions]
    other = xyz[adjacent]
    step = env.grid.step
    progress = (math.dist(pos, goal)-np.linalg.norm(other-goal, axis=1))/step
    vertical = (abs(pos[1]-goal[1])-abs(other[:, 1]-goal[1]))/step
    returns = [v in env.visited for v in adjacent.tolist()]
    exits = (env.links[adjacent] >= 0).mean(1)
    bend = (np.zeros(len(actions)) if previous is None
            else np.cos((actions-previous)*np.pi/4))
    return actions, np.column_stack((progress, vertical, returns, forecast[adjacent], exits, bend))


def episode(env, forecast, policy, start, goal, rng=None, limit=24, closed=()):
    """Sample a rollout or use a frozen greedy policy if rng is absent.

    The environment's cost can use historical outcomes for training.
    The actor only sees a map-based forecast, including for evaluation.
    """
    env.reset(start, goal, limit=limit, closed=closed)
    gradients, rewards = [], []
    previous = None
    while not env.done:
        actions, x = decisions(env, forecast, previous)
        if not len(actions):
            break
        scores = x @ policy
        if rng is None:
            k = scores.argmax()
        else:
            prob = np.exp(scores-scores.max())
            prob /= prob.sum()
            k = rng.choice(len(actions), p=prob)
            gradients.append(x[k]-prob @ x)
        previous = int(actions[k])
        _, reward, _, _, _ = env.step(previous)
        rewards.append(reward)
    reached = env.node == goal
    if rewards and not reached:
        rewards[-1] -= 20
    return reached, np.asarray(rewards), np.asarray(gradients)
