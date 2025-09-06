#ifndef IO_FLOW_SYNTHETIC_H
#define IO_FLOW_SYNTHETIC_H

#include "../utils/DistributionTypes.h"
#include "../utils/RandomGenerator.h"
#include "IO_Flow_Base.h"
#include <string>

#include <cmath>
#include <iostream>
#include <random>
#include <vector>

#include <cassert>
#include <cmath>
#include <cstdint>
#include <mutex>

namespace Host_Components {

static inline double RandomDouble(double min = 0.0, double max = 1.0) {
    static std::default_random_engine generator;
    static std::uniform_real_distribution<double> uniform(min, max);
    return uniform(generator);
}

// Function to generate Zipf distributed read requests
template <typename Value> class Generator {
  public:
    virtual Value Next() = 0;
    virtual Value Last() = 0;
    virtual ~Generator() {}
};

class ZipfianGenerator : public Generator<uint64_t> {
  public:
    constexpr static const double kZipfianConst = 0.99;
    static const uint64_t kMaxNumItems = (UINT64_MAX >> 24);

    ZipfianGenerator(uint64_t min, uint64_t max, double zipfian_const = kZipfianConst)
        : num_items_(max - min + 1), base_(min), theta_(zipfian_const), zeta_n_(0), n_for_zeta_(0) {
        assert(num_items_ >= 2 && num_items_ < kMaxNumItems);
        zeta_2_ = Zeta(2, theta_);
        alpha_ = 1.0 / (1.0 - theta_);
        RaiseZeta(num_items_);
        eta_ = Eta();

        Next();
    }

    ZipfianGenerator(uint64_t num_items) : ZipfianGenerator(0, num_items - 1, kZipfianConst) {}

    uint64_t Next(uint64_t num_items);

    uint64_t Next() { return Next(num_items_); }

    uint64_t Last();

  private:
    ///
    /// Compute the zeta constant needed for the distribution.
    /// Remember the number of items, so if it is changed, we can recompute zeta.
    ///
    void RaiseZeta(uint64_t num) {
        assert(num >= n_for_zeta_);
        zeta_n_ = Zeta(n_for_zeta_, num, theta_, zeta_n_);
        n_for_zeta_ = num;
    }

    double Eta() { return (1 - std::pow(2.0 / num_items_, 1 - theta_)) / (1 - zeta_2_ / zeta_n_); }

    ///
    /// Calculate the zeta constant needed for a distribution.
    /// Do this incrementally from the last_num of items to the cur_num.
    /// Use the zipfian constant as theta. Remember the new number of items
    /// so that, if it is changed, we can recompute zeta.
    ///
    static double Zeta(uint64_t last_num, uint64_t cur_num, double theta, double last_zeta) {
        double zeta = last_zeta;
        for (uint64_t i = last_num + 1; i <= cur_num; ++i) {
            zeta += 1 / std::pow(i, theta);
        }
        return zeta;
    }

    static double Zeta(uint64_t num, double theta) { return Zeta(0, num, theta, 0); }

    uint64_t num_items_;
    uint64_t base_; /// Min number of items to generate

    // Computed parameters for generating the distribution
    double theta_, zeta_n_, eta_, alpha_, zeta_2_;
    uint64_t n_for_zeta_; /// Number of items used to compute zeta_n
    uint64_t last_value_;
    std::mutex mutex_;
};

class ParetoGenerator : public Generator<uint64_t> {
  public:
    constexpr static const double kParetoConst = 0.99;
    static const uint64_t kMaxNumItems = (UINT64_MAX >> 24);

    ParetoGenerator(uint64_t min, uint64_t max, double pareto_const = kParetoConst)
        : num_items_(max - min + 1), base_(min), theta_(pareto_const), zeta_n_(0), n_for_zeta_(0) {
        assert(num_items_ >= 2 && num_items_ < kMaxNumItems);
        zeta_2_ = Zeta(2, theta_);
        alpha_ = 1.0 / (1.0 - theta_);
        RaiseZeta(num_items_);
        eta_ = Eta();
        pareto_pow_ = std::log(pareto_const) / std::log(1 - pareto_const);

        Next();
    }

    ParetoGenerator(uint64_t num_items) : ParetoGenerator(0, num_items - 1, kParetoConst) {}

    uint64_t Next(uint64_t num_items);

    uint64_t Next() { return Next(num_items_); }

    uint64_t Last();

  private:
    void RaiseZeta(uint64_t num) {
        assert(num >= n_for_zeta_);
        zeta_n_ = Zeta(n_for_zeta_, num, theta_, zeta_n_);
        n_for_zeta_ = num;
    }

    double Eta() { return (1 - std::pow(2.0 / num_items_, 1 - theta_)) / (1 - zeta_2_ / zeta_n_); }

    static double Zeta(uint64_t last_num, uint64_t cur_num, double theta, double last_zeta) {
        double zeta = last_zeta;
        for (uint64_t i = last_num + 1; i <= cur_num; ++i) {
            zeta += 1 / std::pow(i, theta);
        }
        return zeta;
    }

    static double Zeta(uint64_t num, double theta) { return Zeta(0, num, theta, 0); }

    uint64_t num_items_;
    uint64_t base_;
    double theta_, zeta_n_, eta_, alpha_, zeta_2_, pareto_pow_;
    uint64_t n_for_zeta_;
    uint64_t last_value_;
    std::mutex mutex_;
};

class NormalGenerator {
  public:
    NormalGenerator(double mean, double stddev) : distribution_(mean, stddev), generator_(std::random_device{}()) {}

    double generate() { return distribution_(generator_); }

  private:
    std::normal_distribution<double> distribution_;
    std::mt19937 generator_;
};

class UniformGenerator {
  public:
    UniformGenerator(uint64_t min, uint64_t max) : distribution_(min, max), generator_(std::random_device{}()) {}

    uint64_t generate() { return distribution_(generator_); }

  private:
    std::uniform_int_distribution<uint64_t> distribution_;
    std::mt19937_64 generator_;
};

class IO_Flow_Synthetic : public IO_Flow_Base {
  public:
    IO_Flow_Synthetic(const sim_object_id_type &name, uint16_t flow_id, LHA_type start_lsa_on_device, LHA_type end_lsa_on_device, double working_set_ratio,
                      uint16_t io_queue_id, uint16_t nvme_submission_queue_size, uint16_t nvme_completion_queue_size,
                      IO_Flow_Priority_Class::Priority priority_class, double read_ratio, Utils::Address_Distribution_Type address_distribution,
                      double hot_address_ratio, Utils::Request_Size_Distribution_Type request_size_distribution, unsigned int average_request_size,
                      unsigned int variance_request_size, Utils::Request_Generator_Type generator_type, sim_time_type Average_inter_arrival_time_nano_sec,
                      unsigned int average_number_of_enqueued_requests, bool generate_aligned_addresses, unsigned int alignment_value, int seed,
                      sim_time_type stop_time, double initial_occupancy_ratio, unsigned int total_req_count, HostInterface_Types SSD_device_type,
                      PCIe_Root_Complex *pcie_root_complex, SATA_HBA *sata_hba, bool enabled_logging, sim_time_type logging_period,
                      std::string logging_file_path);
    ~IO_Flow_Synthetic();
    Host_IO_Request *Generate_next_request();
    void NVMe_consume_io_request(Completion_Queue_Entry *);
    void SATA_consume_io_request(Host_IO_Request *);
    void Start_simulation();
    void Validate_simulation_config();
    void Execute_simulator_event(MQSimEngine::Sim_Event *);
    void Get_statistics(Utils::Workload_Statistics &stats, LPA_type (*Convert_host_logical_address_to_device_address)(LHA_type lha));

  private:
    double read_ratio;
    double working_set_ratio;
    Utils::RandomGenerator *random_request_type_generator;
    int random_request_type_generator_seed;
    Utils::Address_Distribution_Type address_distribution;
    double hot_region_ratio;
    Utils::RandomGenerator *random_address_generator;
    int random_address_generator_seed;
    Utils::RandomGenerator *random_hot_cold_generator;
    int random_hot_cold_generator_seed;
    Utils::RandomGenerator *random_hot_address_generator;
    int random_hot_address_generator_seed;
    ZipfianGenerator *zipf_generator;
    ParetoGenerator *pareto_generator;
    UniformGenerator *uniform_generator;
    NormalGenerator *normal_generator;
    LHA_type hot_region_end_lsa;
    LHA_type streaming_next_address;
    Utils::Request_Size_Distribution_Type request_size_distribution;
    unsigned int average_request_size;
    unsigned int variance_request_size;
    Utils::RandomGenerator *random_request_size_generator;
    int random_request_size_generator_seed;
    Utils::Request_Generator_Type generator_type;
    Utils::RandomGenerator *random_time_interval_generator;
    int random_time_interval_generator_seed;
    sim_time_type Average_inter_arrival_time_nano_sec;
    unsigned int average_number_of_enqueued_requests;
    bool generate_aligned_addresses;
    unsigned int alignment_value;
    int seed;
};
} // namespace Host_Components

#endif // !IO_FLOW_SYNTHETIC_H
