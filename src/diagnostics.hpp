#pragma once

#include <ostream>
#include <utility>
#include <vector>

#include <opencv2/dnn.hpp>

namespace behind_you {

// The start-up lines about the libraries in use: versions, and where inference can run.
void printDiagnostics(std::ostream& out);

// One line, "dnn backends: BACKEND/TARGET ...". Which pairs exist decides where inference can
// run on this machine. A pair without a known name prints as its two numbers.
void printDnnBackends(std::ostream& out,
                      const std::vector<std::pair<cv::dnn::Backend, cv::dnn::Target>>& backends);

}  // namespace behind_you
