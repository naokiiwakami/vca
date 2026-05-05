mod config;

use analog3::{
    self,
    addresses_common::*,
    definitions::*,
    mcp47x6::{self, Mcp47x6},
    rng,
    storage::{self, load_string, load_u16, load_u32},
};
use core::sync::atomic::{AtomicU32, Ordering};
use defmt::debug;
use embassy_executor::Spawner;
use embassy_futures::select::{Either3, select3};
use embassy_stm32::{
    flash::Error,
    i2c::{I2c, Master},
    mode::Async,
};
use embassy_sync::{
    blocking_mutex::raw::ThreadModeRawMutex,
    channel::{self, Channel},
    mutex::Mutex,
    signal::Signal,
};
use heapless::String;

use crate::{
    addresses::ADDR_OFFSET_ZERO_POINT,
    input_reader::{InputReaderInfo, get_reader_info_receiver},
};

use self::config::VcaConfig;

static CHANNEL_CALIB: Channel<ThreadModeRawMutex, CalibRequest, 8> = Channel::new();

static SIGNAL_STORAGE: Signal<ThreadModeRawMutex, Result<Value, Error>> = Signal::new();

static UID: AtomicU32 = AtomicU32::new(u32::MAX);
static NAME: Mutex<ThreadModeRawMutex, String<A3_MAX_PROP_DATA_SIZE>> = Mutex::new(String::new());

/// Loads UID of this module from the flash memory. If the UID is not determined yet,
/// the method creates one and save it.
async fn load_uid() {
    debug!("loading UID");
    let mut uid = load_u32(A3_ADDR_MODULE_UID, &SIGNAL_STORAGE).await;
    debug!("loaded UID: {=u32:#x}", uid);
    if uid == u32::MAX {
        uid = rng::RNG.random_u32() & 0x1fffffff; // a 29-bit random value
        debug!("generated UID={:#x}", uid);
        storage::save(A3_ADDR_MODULE_UID, Value::U32(uid), &SIGNAL_STORAGE)
            .await
            .unwrap();
    }
    UID.store(uid, Ordering::Relaxed);
}

pub fn get_uid() -> u32 {
    UID.load(Ordering::Relaxed)
}

pub fn get_calib_request_sender() -> channel::Sender<'static, ThreadModeRawMutex, CalibRequest, 8> {
    CHANNEL_CALIB.sender()
}

/// Loads name of this module from the flash memory. If the name is not determined yet,
/// the method uses the default name and save it.
async fn load_name() {
    let mut loaded_name = load_string(A3_ADDR_MODULE_NAME, &SIGNAL_STORAGE).await;
    debug!("loaded name: {}", loaded_name.as_str());
    if loaded_name.len() == 0 {
        loaded_name = String::try_from("Amps").unwrap();
        storage::save(
            A3_ADDR_MODULE_NAME,
            Value::Text(loaded_name.clone()),
            &SIGNAL_STORAGE,
        )
        .await
        .unwrap();
    }
    let mut name = NAME.lock().await;
    name.clone_from(&loaded_name);
}

pub async fn get_name() -> String<A3_MAX_PROP_DATA_SIZE> {
    let s = NAME.lock().await;
    let mut name = String::<A3_MAX_PROP_DATA_SIZE>::new();
    name.clone_from(&s);
    name
}

pub async fn start(spawner: Spawner, i2c: I2c<'static, Async, Master>, calibration_enabled: bool) {
    defmt::debug!("VCA started");
    let mut config = VcaConfig::new();
    retrieve_stored_config(&mut config).await;
    let vca = Vca::new(config, i2c);
    spawner.spawn(run_vca(vca, calibration_enabled).unwrap());
}

async fn retrieve_stored_config(_config: &mut VcaConfig) {
    load_uid().await;
    load_name().await;
}

#[embassy_executor::task]
async fn run_vca(mut vca: Vca, calibration_enabled: bool) {
    vca.initialize().await;
    if calibration_enabled {
        vca.run_calib().await;
    }
    vca.run().await;
}

struct Vca {
    pub config: VcaConfig,
    i2c: I2c<'static, Async, Master>,
    pub dac_cv_depth: Mcp47x6,
    pub dac_offset: Mcp47x6,
    pub offset_zero_point: u16,
}

impl Vca {
    pub fn new(config: VcaConfig, i2c: I2c<'static, Async, Master>) -> Self {
        let dac_cv_depth = Mcp47x6::new(mcp47x6::Address::A0);
        let dac_offset = Mcp47x6::new(mcp47x6::Address::A1);

        Self {
            config,
            i2c,
            dac_cv_depth,
            dac_offset,
            offset_zero_point: 0x8000,
        }
    }

    pub async fn initialize(&mut self) {
        self.load_offset_zero_point().await;
        self.dac_cv_depth
            .initialize(&mut self.i2c, Default::default())
            .await
            .unwrap();
        self.dac_offset
            .initialize(&mut self.i2c, Default::default())
            .await
            .unwrap();
        self.dac_cv_depth.update(&mut self.i2c, 0).await.unwrap();
        self.dac_offset.update(&mut self.i2c, 0x8000).await.unwrap();
    }

    async fn load_offset_zero_point(&mut self) {
        let mut zero_point = load_u16(ADDR_OFFSET_ZERO_POINT, &SIGNAL_STORAGE).await;
        if zero_point == u16::MAX {
            zero_point = 0x8000;
        }
        self.offset_zero_point = zero_point;
    }

    async fn save_offset_zero_point(&mut self) {
        storage::save(
            ADDR_OFFSET_ZERO_POINT,
            Value::U16(self.offset_zero_point),
            &SIGNAL_STORAGE,
        )
        .await
        .unwrap();
    }

    pub async fn run_calib(&mut self) {
        let calib_request_receiver = CHANNEL_CALIB.receiver();
        let forwarder_receiver = analog3::get_forwarder_receiver();
        let mut reader_info_receiver = get_reader_info_receiver().await;
        loop {
            match select3(
                calib_request_receiver.receive(),
                forwarder_receiver.receive(),
                reader_info_receiver.changed(),
            )
            .await
            {
                Either3::First(request) => match request {
                    CalibRequest::SetZeroPoint(value) => {
                        self.offset_zero_point = value;
                    }
                    CalibRequest::Smash => {
                        self.save_offset_zero_point().await;
                        break;
                    }
                },
                Either3::Second(_) => {}
                Either3::Third(reader_info) => self.update(reader_info).await,
            }
        }
    }

    pub async fn run(&mut self) {
        let prop_request_receiver = analog3::get_prop_request_receiver();
        let forwarder_receiver = analog3::get_forwarder_receiver();
        let mut reader_info_receiver = get_reader_info_receiver().await;
        loop {
            match select3(
                prop_request_receiver.receive(),
                forwarder_receiver.receive(),
                reader_info_receiver.changed(),
            )
            .await
            {
                Either3::First(request) => self.config.handle_request(request),
                Either3::Second(_) => {} // read and drop
                Either3::Third(reader_info) => self.update(reader_info).await,
            }
        }
    }

    async fn update(&mut self, reader_info: InputReaderInfo) {
        self.dac_cv_depth
            .update(&mut self.i2c, reader_info.cv_depth)
            .await
            .unwrap();
        let offset = self.calc_offset(reader_info.offset);
        self.dac_offset.update(&mut self.i2c, offset).await.unwrap();
        self.config.translate(reader_info);
    }

    fn calc_offset(&self, input: i16) -> u16 {
        let amount = input.abs() as u32 * 2;
        let mapped = ((amount * amount) >> 17) as i32 * input.signum() as i32;
        (mapped + self.offset_zero_point as i32).clamp(0, u16::MAX as i32) as u16
    }
}

pub enum CalibRequest {
    SetZeroPoint(u16),
    Smash,
}
