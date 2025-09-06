#ifndef DEFINITIONS_H
#define DEFINITIONS_H

#include<cstdint>
#include<string>
#include<iostream>

typedef uint64_t sim_time_type;
typedef uint16_t stream_id_type;
typedef sim_time_type data_timestamp_type;

#define INVALID_TIME 18446744073709551615ULL
#define TSTART 0
#define INVALID_TIME_STAMP 18446744073709551615ULL
#define MAXIMUM_TIME 18446744073709551615ULL
#define ONE_SECOND 1000000000
typedef std::string sim_object_id_type;

#define CurrentTimeStamp Simulator->Time()
#define PRINT_ERROR(MSG) {\
							std::cerr << "ERROR:" ;\
							std::cerr << MSG << std::endl; \
							std::cin.get();\
							exit(1);\
						 }
#define PRINT_MESSAGE(M) std::cout << M << std::endl;
#define DEBUG(M) //std::cout<<M<<std::endl;
#define DEBUG2(M) //std::cout<<M<<std::endl;
#define SIM_TIME_TO_MICROSECONDS_COEFF 1000
#define SIM_TIME_TO_SECONDS_COEFF 1000000000

// #define INFO(M) std::cout << "\033[1;36m" << "[INFO]: " << M << "\033[0m" << std::endl
// #define WARN(M) std::cout << "\033[1;33m" << "[WARN]: " << M << "\033[0m" << std::endl
// #define ERRO(M) { std::cout << "\033[1;31m" << "[ERRO]: " << M << "\033[0m" << std::endl; PRINT_ERROR("SERIOUS ERROR OCCURED!") }
// #define STAT(M) std::cout << "\033[1;32m" << "[STAT]: " << M << "\033[0m" << std::endl
#define INFO(M) std::cout << "[INFO]: " << M << std::endl
#define WARN(M) std::cout << "[WARN]: " << M << std::endl
#define ERRO(M) { std::cout << "[ERRO]: " << M << std::endl; PRINT_ERROR("SERIOUS ERROR OCCURED!") }
#define STAT(M) std::cout << "[STAT]: " << M << std::endl

#endif // !DEFINITIONS_H
