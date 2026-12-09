#ifndef DEV_RECORD_TEST_H_
#define DEV_RECORD_TEST_H_

// Recorder self-test (d3d_record_test=on), run once before the game starts. DEV_TOOLS only.

namespace ug2 { namespace dev {

// Logs a hash per random frame; true when the checks passed.
bool recordTest();
// Flush context checks (flush_test.cpp).
bool flushContextTest();

}}

#endif /* !DEV_RECORD_TEST_H_ */
