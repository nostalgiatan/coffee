//! Wait for connections and shutdown on Linux and macOS without a timer thread.
//! Closing the write half of a private pair is a persistent, one-shot signal.
//! A shutdown immediately before poll is therefore not lost.
use std::io;
use std::net::Shutdown;
use std::os::fd::AsRawFd;
use std::os::unix::net::UnixStream;

#[repr(C)]
struct PollFd {
    fd: std::ffi::c_int,
    events: std::ffi::c_short,
    revents: std::ffi::c_short,
}

#[cfg(target_os = "linux")]
type Nfds = std::ffi::c_ulong;
#[cfg(target_os = "macos")]
type Nfds = std::ffi::c_uint;

unsafe extern "C" {
    fn poll(fds: *mut PollFd, nfds: Nfds, timeout: std::ffi::c_int) -> std::ffi::c_int;
}

pub(super) struct Wake(UnixStream, UnixStream);

impl Wake {
    pub(super) fn new() -> io::Result<Self> {
        UnixStream::pair().map(|(r, w)| Self(r, w))
    }

    pub(super) fn signal(&self) {
        let _ = self.1.shutdown(Shutdown::Write);
    }

    pub(super) fn wait(&self, listener: &impl AsRawFd) -> io::Result<bool> {
        const POLLIN: i16 = 1;
        let mut fds = [listener.as_raw_fd(), self.0.as_raw_fd()].map(|fd| PollFd {
            fd,
            events: POLLIN,
            revents: 0,
        });
        loop {
            // SAFETY: both sockets remain borrowed until poll returns. The array
            // holds exactly two writable pollfd records with the platform ABI.
            let rc = unsafe { poll(fds.as_mut_ptr(), fds.len() as Nfds, -1) };
            if rc >= 0 {
                // Shutdown wins even if a new client is also waiting.
                return Ok(fds[1].revents == 0 && fds[0].revents & POLLIN != 0);
            }
            let err = io::Error::last_os_error();
            if err.kind() != io::ErrorKind::Interrupted {
                return Err(err);
            }
        }
    }
}
