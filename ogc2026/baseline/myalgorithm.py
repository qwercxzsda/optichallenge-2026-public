from __future__ import annotations

from typing import Any

from src import Instance, solve
from src.runtime_policy import solver_params
from src.solution.serialization import Solution

RETURN_MARGIN_SECONDS = 5.0


def _solver_timelimit(timelimit: float) -> float:
    return max(0.0, float(timelimit) - RETURN_MARGIN_SECONDS)


def algorithm(prob_info: dict[str, Any], timelimit: float = 60) -> Solution:
    params = solver_params(prob_info, _solver_timelimit(timelimit))
    instance = Instance.from_dict(prob_info)
    result = solve(instance, params)
    return result.solution
