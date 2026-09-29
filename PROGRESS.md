1) Digital Logic Analyzer: Period, frequency, & duty cycle
    a) Achieved basic period & frequency measurements
        1) To find the period, core 1 samples gpio pin & pushes to FIFO. Core 0 pops FIFO and samples the time of each rising edge (in μs) before performing and printing a difference calculation between the last two rising edges' times when a rising edge is detected.
        <C> 9/22/2026