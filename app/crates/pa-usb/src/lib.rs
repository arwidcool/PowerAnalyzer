//! The unit's update loader on Windows: its interface GUID comes with the device (MS OS 2.0 descriptors), so WinUSB is there
//! without an installed driver. The only crate with `unsafe`: thin calls, every result checked. NOT TESTED on hardware: the
//! unit's USB 2.0 links R80 and R81 are not fitted (12-26).
use pa_update::fwusb::Ep0;

#[cfg(windows)]
mod win {
    use super::Ep0;
    use std::ptr::{null, null_mut};
    use windows_sys::core::GUID;
    use windows_sys::Win32::Devices::DeviceAndDriverInstallation::*;
    use windows_sys::Win32::Devices::Usb::*;
    use windows_sys::Win32::Foundation::{CloseHandle, GetLastError, GENERIC_READ, GENERIC_WRITE, HANDLE, INVALID_HANDLE_VALUE};
    use windows_sys::Win32::Storage::FileSystem::{CreateFileW, FILE_ATTRIBUTE_NORMAL, FILE_FLAG_OVERLAPPED, FILE_SHARE_READ, FILE_SHARE_WRITE, OPEN_EXISTING};

    /// {B0260B3B-04A1-48AE-B911-2C41ABCFE3C2}: src/loader/Loader.cpp, MsSet
    const LOADER: GUID = GUID { data1: 0xB026_0B3B, data2: 0x04A1, data3: 0x48AE, data4: [0xB9, 0x11, 0x2C, 0x41, 0xAB, 0xCF, 0xE3, 0xC2] };

    pub struct Loader {
        file: HANDLE,
        usb: WINUSB_INTERFACE_HANDLE,
    }

    /// Path of the first loader that is plugged in.
    fn path() -> Option<Vec<u16>> {
        // SAFETY: the list is closed on every way out; the buffers outlive the calls and carry their sizes.
        unsafe {
            let list = SetupDiGetClassDevsW(&LOADER, null(), null_mut(), DIGCF_PRESENT | DIGCF_DEVICEINTERFACE);
            if list == INVALID_HANDLE_VALUE as isize {
                return None;
            }
            let mut dev: SP_DEVICE_INTERFACE_DATA = std::mem::zeroed();
            dev.cbSize = size_of::<SP_DEVICE_INTERFACE_DATA>() as u32;
            let mut out = None;
            if SetupDiEnumDeviceInterfaces(list, null(), &LOADER, 0, &mut dev) != 0 {
                let mut buf = vec![0u32; 512]; // u32: the detail struct's alignment
                let d = buf.as_mut_ptr().cast::<SP_DEVICE_INTERFACE_DETAIL_DATA_W>();
                (*d).cbSize = size_of::<SP_DEVICE_INTERFACE_DETAIL_DATA_W>() as u32;
                if SetupDiGetDeviceInterfaceDetailW(list, &dev, d, 2048, null_mut(), null_mut()) != 0 {
                    let text = &raw const (*d).DevicePath as *const u16;
                    let max = (2048 - 4) / 2;
                    let n = (0..max).take_while(|&i| *text.add(i) != 0).count();
                    out = Some((0..n).map(|i| *text.add(i)).chain([0]).collect());
                }
            }
            SetupDiDestroyDeviceInfoList(list);
            out
        }
    }

    impl Loader {
        /// The loader when it is there, None when not.
        pub fn open() -> Result<Option<Loader>, String> {
            let Some(p) = path() else { return Ok(None) };
            // SAFETY: p ends with 0; the handles are owned by Loader, or closed here when the second call fails.
            unsafe {
                let file = CreateFileW(p.as_ptr(), GENERIC_READ | GENERIC_WRITE, FILE_SHARE_READ | FILE_SHARE_WRITE, null(), OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL | FILE_FLAG_OVERLAPPED, null_mut());
                if file == INVALID_HANDLE_VALUE {
                    return Err(format!("USB loader in use. Error {}.", GetLastError()));
                }
                let mut usb: WINUSB_INTERFACE_HANDLE = null_mut();
                if WinUsb_Initialize(file, &mut usb) == 0 {
                    let e = GetLastError();
                    CloseHandle(file);
                    return Err(format!("USB loader not opened. Error {e}."));
                }
                let ms: u32 = 5000;
                WinUsb_SetPipePolicy(usb, 0, PIPE_TRANSFER_TIMEOUT, 4, (&raw const ms).cast());
                Ok(Some(Loader { file, usb }))
            }
        }

        fn control(&mut self, typ: u8, request: u8, value: u16, buf: &mut [u8]) -> Result<usize, String> {
            let len = u16::try_from(buf.len()).map_err(|_| "Transfer too long.")?;
            let s = WINUSB_SETUP_PACKET { RequestType: typ, Request: request, Value: value, Index: 0, Length: len };
            let mut n = 0u32;
            // SAFETY: buf lives through the call, which waits; Length is its size.
            let ok = unsafe { WinUsb_ControlTransfer(self.usb, s, buf.as_mut_ptr(), u32::from(len), &mut n, null()) };
            if ok == 0 {
                // SAFETY: reads this thread's error.
                return Err(format!("USB request {request} failed. Error {}.", unsafe { GetLastError() }));
            }
            Ok(n as usize)
        }
    }

    impl Ep0 for Loader {
        fn send(&mut self, request: u8, value: u16, data: &[u8]) -> Result<(), String> {
            let mut d = data.to_vec();
            self.control(0x40, request, value, &mut d).map(|_| ())
        }
        fn read(&mut self, request: u8, bytes: u16) -> Result<Vec<u8>, String> {
            let mut d = vec![0; usize::from(bytes)];
            let n = self.control(0xC0, request, 0, &mut d)?;
            d.truncate(n);
            Ok(d)
        }
    }

    impl Drop for Loader {
        fn drop(&mut self) {
            // SAFETY: both were opened by open() and are closed once.
            unsafe {
                WinUsb_Free(self.usb);
                CloseHandle(self.file);
            }
        }
    }
}

#[cfg(not(windows))]
mod win {
    pub struct Loader;
    impl Loader {
        pub fn open() -> Result<Option<Loader>, String> {
            Ok(None)
        }
    }
    impl super::Ep0 for Loader {
        fn send(&mut self, _: u8, _: u16, _: &[u8]) -> Result<(), String> {
            Err("Windows only.".into())
        }
        fn read(&mut self, _: u8, _: u16) -> Result<Vec<u8>, String> {
            Err("Windows only.".into())
        }
    }
}

pub use win::Loader;

/// Waits for the loader, at most this long.
pub fn wait(ms: u64) -> Result<Loader, String> {
    let end = std::time::Instant::now() + std::time::Duration::from_millis(ms);
    loop {
        if let Ok(Some(l)) = Loader::open() {
            return Ok(l);
        }
        if std::time::Instant::now() > end {
            return Err("No USB loader found.".into());
        }
        std::thread::sleep(std::time::Duration::from_millis(100));
    }
}
