#pragma once
#include <stddef.h>
#include <stdint.h>
#include <string>
#include <vector>
#include <functional>
using PcmSink=std::function<bool(const int16_t*,size_t)>;
// start_s > 0: starts there (seek; a long recording resumed after a restart); *started_at = where it really started
// (0 when the seek failed: then the caller drops the frames before start itself)
bool decode_audio(const std::vector<unsigned char>&bytes,const PcmSink &sink,std::string &error,double start_s=0,double *started_at=nullptr);
