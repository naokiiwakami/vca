mod config;

use analog3::{
    self, IndicatorRequest,
    addresses_common::*,
    definitions::*,
    mcp47x6::{self, Mcp47x6},
    rng::{self, make_local_rng},
    storage::{self, load_string, load_u8, load_u16, load_u16_or_default, load_u32},
    utils::BackoffBlinker,
};
use core::future::pending;
use core::sync::atomic::{AtomicU32, Ordering};
use defmt::{debug, warn};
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
    pubsub::{self, PubSubChannel},
    signal::Signal,
};
use embassy_time::Timer;
use heapless::String;

use crate::{
    input_reader::{InputReaderInfo, get_reader_info_receiver},
    patch_controller::{LedColor, PatchControllerRequest, get_patch_controller_request_sender},
};

use self::config::VcaConfig;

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

pub async fn start(spawner: Spawner, i2c: I2c<'static, Async, Master>) {
    defmt::debug!("VCA started");
    let mut config = VcaConfig::new();
    retrieve_stored_config(&mut config).await;
    // spawner.spawn(run_config().unwrap());
    spawner.spawn(run_vca(config, i2c).unwrap());
}

async fn retrieve_stored_config(_config: &mut VcaConfig) {
    load_uid().await;
    load_name().await;
}

#[embassy_executor::task]
async fn run_vca(config: VcaConfig, i2c: I2c<'static, Async, Master>) {
    let mut vca = Vca::new(config, i2c);
    splash_screen().await;
    analog3::start_operation().await;
    vca.run().await;
    // pending::<()>().await;
}

struct Vca {
    pub config: VcaConfig,
    i2c: I2c<'static, Async, Master>,
    pub dac_cv_depth: Mcp47x6,
    pub dac_offset: Mcp47x6,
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
        }
    }

    pub async fn run(&mut self) {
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
        let offset = (reader_info.offset as i32 + 0x8000).clamp(0, u16::MAX as i32) as u16;
        self.dac_offset.update(&mut self.i2c, offset).await.unwrap();
        self.config.translate(reader_info);
    }
}

async fn splash_screen() {
    let rng = make_local_rng();
    let mut a3_blinker = BackoffBlinker::new(&rng, 5);
    let mut patch_controller_blinker = BackoffBlinker::new(&rng, 5);
    let pc_request_sender = get_patch_controller_request_sender();
    let a3_request_sender = analog3::get_indicator_request_sender();
    while patch_controller_blinker.remaining > 0 || a3_blinker.remaining > 0 {
        Timer::after_millis(1).await;
        if patch_controller_blinker.check() {
            pc_request_sender
                .send(PatchControllerRequest::OperateIndicator {
                    led_color: if patch_controller_blinker.index == 0 {
                        LedColor::Red
                    } else {
                        LedColor::Green
                    },
                    is_high: patch_controller_blinker.turn_on,
                })
                .await;
        }
        if a3_blinker.check() {
            let request = if a3_blinker.turn_on {
                if a3_blinker.index == 0 {
                    IndicatorRequest::SetRedLed
                } else {
                    IndicatorRequest::SetBlueLed
                }
            } else {
                if a3_blinker.index == 0 {
                    IndicatorRequest::ResetRedLed
                } else {
                    IndicatorRequest::ResetBlueLed
                }
            };
            a3_request_sender.send(request).await;
        }
    }
    Timer::after_millis(300).await;
}
