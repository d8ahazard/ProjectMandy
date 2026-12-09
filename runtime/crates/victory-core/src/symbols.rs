//! Serialises this runtime's known DbgHelp callers. Microsoft documents all
//! DbgHelp entry points as single-threaded, including different session keys.
//! Hold only across symbol-library work, never while suspending a thread or
//! holding a game/GPU lock. The sampler unwinds with ntdll RtlVirtualUnwind
//! after resuming its target; that does not use DbgHelp. External consumers
//! such as std's panic backtrace cannot participate in this private lock.
use std::sync::{Mutex, MutexGuard};

static DBGHELP: Mutex<()> = Mutex::new(());

pub fn lock() -> MutexGuard<'static, ()> {
    DBGHELP.lock().unwrap_or_else(|e| e.into_inner())
}
