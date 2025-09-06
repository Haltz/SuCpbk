import os

class TraceFileUtils:
    @staticmethod
    def get_msr_cambrigde_traces():
        traces = []
        for root, dirs, files in os.walk("/data/haltz/trace-tools/output_traces/output_msrc_traces/"):
            for file in files:
                traces.append(os.path.join(root, file))
        print(traces)

if __name__ == "__main__":
    TraceFileUtils.get_msr_cambrigde_traces()