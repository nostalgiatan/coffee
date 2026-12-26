//! Wake the TCP accept loop on FD_ACCEPT or after a shutdown reply.
use std::io;
use std::net::{TcpListener, TcpStream};
use std::os::windows::io::{AsRawHandle, AsRawSocket, FromRawHandle, OwnedHandle, RawHandle};
use std::ptr;

const FD_ACCEPT: i32 = 1 << 3;

#[repr(C)]
#[derive(Default)]
struct NetworkEvents {
    mask: i32,
    errors: [i32; 10],
}

#[link(name = "ws2_32")]
unsafe extern "system" {
    fn WSAEventSelect(socket: usize, event: RawHandle, mask: i32) -> i32;
    fn WSAEnumNetworkEvents(socket: usize, event: RawHandle, events: *mut NetworkEvents) -> i32;
    fn WSAGetLastError() -> i32;
}

#[link(name = "kernel32")]
unsafe extern "system" {
    fn CreateEventW(attrs: RawHandle, manual: i32, initial: i32, name: *const u16) -> RawHandle;
    fn SetEvent(event: RawHandle) -> i32;
    fn WaitForMultipleObjects(count: u32, handles: *const RawHandle, all: i32, ms: u32) -> u32;
}

fn event() -> io::Result<OwnedHandle> {
    // SAFETY: unnamed, manual-reset, initially unsignaled. Transfer ownership once.
    let handle = unsafe { CreateEventW(ptr::null_mut(), 1, 0, ptr::null()) };
    if handle.is_null() {
        return Err(io::Error::last_os_error());
    }
    Ok(unsafe { OwnedHandle::from_raw_handle(handle) })
}

fn check(status: i32) -> io::Result<()> {
    if status == 0 {
        Ok(())
    } else {
        Err(io::Error::from_raw_os_error(unsafe { WSAGetLastError() }))
    }
}

pub(super) struct Wake {
    shutdown: OwnedHandle,
    incoming: OwnedHandle,
}

impl Wake {
    pub(super) fn new() -> io::Result<Self> {
        Ok(Self {
            shutdown: event()?,
            incoming: event()?,
        })
    }

    pub(super) fn register(&self, listener: &TcpListener) -> io::Result<()> {
        // The host state outlives the listener and every accepted stream.
        check(unsafe {
            WSAEventSelect(
                listener.as_raw_socket() as usize,
                self.incoming.as_raw_handle(),
                FD_ACCEPT,
            )
        })
    }

    pub(super) fn signal(&self) {
        // Persistent even if the accept loop has not yet started waiting.
        unsafe { SetEvent(self.shutdown.as_raw_handle()) };
    }

    pub(super) fn wait(&self, listener: &TcpListener) -> io::Result<bool> {
        let handles = [self.shutdown.as_raw_handle(), self.incoming.as_raw_handle()];
        // SAFETY: both handles remain borrowed until the wait completes.
        match unsafe { WaitForMultipleObjects(2, handles.as_ptr(), 0, u32::MAX) } {
            0 => Ok(false), // Shutdown wins if both are ready.
            1 => {
                // Atomically consume the network events and reset the event object.
                let mut events = NetworkEvents::default();
                check(unsafe {
                    WSAEnumNetworkEvents(listener.as_raw_socket() as usize, handles[1], &mut events)
                })?;
                Ok(true)
            }
            _ => Err(io::Error::last_os_error()),
        }
    }
}

// An accepted socket inherits event selection. Cancel it before restoring
// blocking I/O, otherwise Winsock can reject the mode change.
pub(super) fn detach(stream: &TcpStream) -> io::Result<()> {
    check(unsafe { WSAEventSelect(stream.as_raw_socket() as usize, ptr::null_mut(), 0) })
}

#[test]
fn shutdown_before_wait_is_persistent() {
    let wake = Wake::new().unwrap();
    let listener = TcpListener::bind("127.0.0.1:0").unwrap();
    wake.register(&listener).unwrap();
    wake.signal();
    assert!(!wake.wait(&listener).unwrap());
    assert!(!wake.wait(&listener).unwrap());
}
