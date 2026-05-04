mod config;

use analog3::{
    self, IndicatorRequest,
    addresses_common::*,
    definitions::*,
    rng::{self, LocalRng, make_local_rng},
    storage::{self, load_string, load_u8, load_u16, load_u16_or_default, load_u32},
    utils::BackoffBlinker,
};
use core::future::pending;
use core::sync::atomic::{AtomicU32, Ordering};
use defmt::{debug, warn};
use embassy_executor::Spawner;
use embassy_futures::select::{Either, select};
use embassy_stm32::{flash::Error, gpio::Output, interrupt, mode::Blocking, pac};
use embassy_sync::{
    blocking_mutex::raw::ThreadModeRawMutex,
    channel::{self, Channel},
    mutex::Mutex,
    pubsub::{self, PubSubChannel},
    signal::Signal,
};
use embassy_time::{Duration, Instant, Timer};
use heapless::String;

use crate::{
    input_reader::get_reader_info_receiver,
    patch_controller::{LedColor, PatchControllerRequest, get_patch_controller_request_sender},
    vca::config::run_config,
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

pub async fn start(spawner: Spawner) {
    defmt::debug!("VCA started");
    let mut config = VcaConfig::new();
    retrieve_stored_config(&mut config).await;
    // spawner.spawn(run_config().unwrap());
    spawner.spawn(run_vca(config).unwrap());
}

async fn retrieve_stored_config(_config: &mut VcaConfig) {
    load_uid().await;
    load_name().await;
}

#[embassy_executor::task]
async fn run_vca(config: VcaConfig) {
    let mut vca = Vca::new(config);
    splash_screen().await;
    analog3::start_operation().await;
    vca.run().await;
    // pending::<()>().await;
}

struct Vca {
    pub config: VcaConfig,
}

impl Vca {
    pub fn new(config: VcaConfig) -> Self {
        Self { config }
    }

    pub async fn run(&mut self) {
        let prop_request_receiver = analog3::get_prop_request_receiver();
        let mut reader_info_receiver = get_reader_info_receiver().await;
        loop {
            match select(
                prop_request_receiver.receive(),
                reader_info_receiver.changed(),
            )
            .await
            {
                Either::First(request) => self.config.handle_request(request),
                Either::Second(reader_info) => self.config.translate(reader_info),
            }
        }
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
