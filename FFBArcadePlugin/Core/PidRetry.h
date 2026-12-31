#pragma once

// Windows drives the effects of a PID wheel with pid.dll, which crashes (access violation, effect number 0) when the
// wheel refuses the report that creates an effect. vJoy refuses a report now and then: its driver takes the report out
// of its queue, then answers ERROR_NO_MORE_ITEMS if the feeder (BackForceFeeder) has not asked for the next one yet,
// or ERROR_OPERATION_ABORTED if the feeder closes at that moment. The feeder never gets such a report.
//
// Makes pid.dll send again a report refused with one of these errors, and only these. To call before the wheel is opened,
// not from DllMain. Only the first call does something.
void RetryRefusedPidReports();
