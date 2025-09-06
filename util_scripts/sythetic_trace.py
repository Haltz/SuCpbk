import random
import time

# random.seed(int(time.time() * 1000) % 1000000) # 设置随机种子
random.seed(2024)

def generate_random_load(num_operations, total_sectors, read_write_ratio, output_path):
    operations = []
    # 确保比例之和为1
    read_ratio, write_ratio = read_write_ratio
    total_ratio = read_ratio + write_ratio
    read_weight = int(read_ratio / total_ratio * 100)  # 转换为百分比权重
    write_weight = int(write_ratio / total_ratio * 100)  # 转换为百分比权重

    for _ in range(num_operations):
        # 生成随机的LBA，确保在设备容量范围内
        lba = random.randint(0, total_sectors - 1)
        
        # 根据读写比例随机选择读或写操作
        rw = random.choices([0, 1], weights=[write_weight, read_weight], k=1)[0]
        
        # 每个操作的大小固定为4KB，即8个扇区
        size = 8
        
        # 时间戳和volume id固定为0
        timestamp = 0
        volume_id = 0
        
        # 将操作添加到列表中
        operations.append((timestamp, volume_id, lba, size, rw))
        if len(operations) % 100000 == 0:
            print(f"{len(operations)} operations generated")
    
    # 写入到指定的输出文件
    with open(output_path, 'w') as f:
        for op in operations:
            f.write(f"{op[0]} {op[1]} {op[2]} {op[3]} {op[4]}\n")
    
    print(f"Random load has been written to {output_path}")

# 设备容量为50GiB
total_capacity_gib = 128
# 每个扇区大小为512字节
sector_size_bytes = 512
lba_size = 8
# 计算总扇区数
total_sectors = (total_capacity_gib * (1024 ** 3)) // sector_size_bytes
total_lbas = total_sectors // lba_size

# 生成100个操作作为示例
num_operations = (50 * 1024 ** 3) // (sector_size_bytes * lba_size)
# 指定输出文件路径
for write_ratio in [0.5, 0.7, 1.0]:
    output_path = "/data/haltz/trace-tools/output_traces/output_synthetic/syn_4KB_w" + str(int(write_ratio * 100))
    # 指定读写比例，例如读50%写50% (0.5, 0.5)

    read_write_ratio = (1 - write_ratio, write_ratio)

    # 调用函数生成负载并写入文件
    generate_random_load(num_operations, total_sectors, read_write_ratio, output_path)