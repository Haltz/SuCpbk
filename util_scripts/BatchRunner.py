#!/bin/python

from concurrent.futures import ProcessPoolExecutor
from typing import List
import time
import random

from TraceRunner import TraceRunner
from dat.msr_cambrigde import (
    msr_cambridge_traces,
    msr_cambridge_trace_postfix,
    msr_cambridge_traces_dir,
)


class BatchRunner:
    def __init__(self, traces: List[str], configurations: List[dict], conf_trace_specific: List[dict]) -> None:
        self.traces = traces
        self.configurations = configurations
        self.conf_trace_specific = conf_trace_specific
        # generate random seeds array, len = len(traces)

    @staticmethod
    def run_trace(conf, trace, synthetic):
        runner = TraceRunner(trace, **conf)
        runner.run(synthetic)

    def run_batch(self, path: str, synthetic):
        with ProcessPoolExecutor() as executor:
            for conf in self.configurations:
                for trace_id, trace in enumerate(self.traces):
                    executor.submit(
                        BatchRunner.run_trace,
                        {"output_dir": path, **conf, **(self.conf_trace_specific[trace_id])},
                        trace,
                        synthetic,
                    )