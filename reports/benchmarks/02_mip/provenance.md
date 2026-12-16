# Equal-budget MIP comparison

The benchmark was run on 6 August 2026 from the same solver snapshot and machine used for both configurations.
Each configuration used seed 2026 on Stage 1 problems 18--20 and 38--40.
Full ALNS used a 270-second ALNS budget with MIP disabled.
The hybrid used a 210-second ALNS budget and a 60-second MIP budget, for the same configured 270-second total.
Both configurations used one problem per process, four NFP threads, four MIP threads when applicable, and three concurrent processes.
Every returned solution passed the official feasibility checker, whose objective matched the solver objective.

The hybrid's measured elapsed times were 271.7--275.1 seconds because fixed graph preparation, validation, and serialization overhead can extend beyond the configured search budgets.
The full-ALNS elapsed times were 270.2--270.8 seconds.
The hybrid therefore received slightly more measured wall time, which does not account for its 0.124% worse geometric-mean objective ratio.
