msr_cambridge_traces_dir = r"/data/haltz/trace-tools/output_traces/output_msrc_traces/"
msr_cambridge_trace_postfix = r".csvascii"
msr_cambridge_traces: dict = {
    # "hm_0": {"Block_No_Per_Plane": 30}, # 13.9392
    "proj_0": {"Block_No_Per_Plane": 25}, # 16.24
    # "prn_0": {"Block_No_Per_Plane": 40}, # 66.3239
    # "prn_1": {"Block_No_Per_Plane": 250}, # 385.181 problematic
    # "usr_2": {"Block_No_Per_Plane": 300}, # 530.392
    # "src1_2": {"Block_No_Per_Plane": 20}, # 33.9161
    # "stg_0": {"Block_No_Per_Plane": 20}, # 16.9554
    "hm_0": {"Block_No_Per_Plane": 25}, # 16.9554
}

ali_traces_dir = r"/data/haltz/trace-tools/output_traces/output_aliblock_traces/"

ali_traces_dir_postfix = r""
ali_traces: dict = {
    "aliblock_31": {"Block_No_Per_Plane": 30}, 
    "aliblock_108": {"Block_No_Per_Plane": 35},  # 39.8981
    "aliblock_125": {"Block_No_Per_Plane": 40},  
    "aliblock_129": {"Block_No_Per_Plane": 60},  
    "aliblock_203": {"Block_No_Per_Plane": 30},  # 30
}

syn_traces_dir = r"/data/haltz/trace-tools/output_traces/output_synthetic/"
syn_traces_dir_postfix = r""
syn_traces: dict = {
    "syn_4KB_w100": {"Block_No_Per_Plane": 30},  # 39.8981
    "syn_4KB_w70": {"Block_No_Per_Plane": 30},  
    "syn_4KB_w50": {"Block_No_Per_Plane": 30},  
}
systor_traces_dir = r"/data/haltz/trace-tools/output_traces/output_systor_traces/"
systor_traces_dir_postfix = r".csv.sorted"
systor_traces: dict = {
    "2016031908-LUN6": {"Block_No_Per_Plane": 32},
    "2016031908-LUN0": {"Block_No_Per_Plane": 32},
    "2016031908-LUN2": {"Block_No_Per_Plane": 32},
}

tencent_traces_dir = r"/data/haltz/trace-tools/output_traces/output_tencent_traces/"
tencent_traces_dir_postfix = r""
tencent_traces: dict = {
    "2018-10-01-00/2018-10-01-00-DEV-1125": {"Block_No_Per_Plane": 75},
    "2018-10-01-01/2018-10-01-01-DEV-1125": {"Block_No_Per_Plane": 75},
    "2018-10-01-02/2018-10-01-02-DEV-1125": {"Block_No_Per_Plane": 75},
}
