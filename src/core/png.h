#pragma once

#include "core/value.h"

// Ảnh RGB, 3 byte mỗi điểm, từ trên xuống dưới, thành nội dung một file PNG.
Bytes encodePng(const Bytes& rgb, int width, int height);
