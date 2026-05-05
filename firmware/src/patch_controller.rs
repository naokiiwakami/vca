use analog3::{IndicatorRequest, rng::make_local_rng, utils::BackoffBlinker};
use embassy_executor::Spawner;
use embassy_stm32::gpio::{Input, Level, Output};
use embassy_sync::{
    blocking_mutex::raw::ThreadModeRawMutex,
    channel::{self, Channel},
    signal::Signal,
};
use embassy_time::{Duration, Instant, Timer};

use crate::{
    definitions::Reply,
    input_reader::{InputReaderRequest, get_reader_info_receiver, get_reader_request_sender},
    vca::{CalibRequest, get_calib_request_sender},
};

static CHANNEL_PATCH_CONTROLLER: Channel<ThreadModeRawMutex, PatchControllerRequest, 2> =
    Channel::new();

static SIGNAL_REPLY: Signal<ThreadModeRawMutex, Reply> = Signal::new();

pub async fn start(
    spawner: Spawner,
    button: Input<'static>,
    ind_red: Output<'static>,
    ind_green: Output<'static>,
) -> bool {
    if button.is_low() {
        spawner.spawn(run_calibrator(spawner, button, ind_red, ind_green).unwrap());
        true
    } else {
        spawner.spawn(run_patch_controller(button, ind_red, ind_green).unwrap());
        spawner.spawn(splash_screen().unwrap());
        false
    }
}

pub async fn diagnose_leds(reply: &'static Signal<ThreadModeRawMutex, ()>) {
    let request_sender = CHANNEL_PATCH_CONTROLLER.sender();
    request_sender
        .send(PatchControllerRequest::DiagnoseLeds { reply })
        .await;
    reply.wait().await;
}

pub async fn diagnose_button(reply: &'static Signal<ThreadModeRawMutex, ()>) {
    let request_sender = CHANNEL_PATCH_CONTROLLER.sender();
    request_sender
        .send(PatchControllerRequest::DiagnoseButton { reply })
        .await;
    reply.wait().await;
}

pub fn get_patch_controller_request_sender()
-> channel::Sender<'static, ThreadModeRawMutex, PatchControllerRequest, 2> {
    CHANNEL_PATCH_CONTROLLER.sender()
}

pub enum LedColor {
    Red,
    Green,
}

pub enum PatchControllerRequest {
    DiagnoseLeds {
        reply: &'static Signal<ThreadModeRawMutex, ()>,
    },
    DiagnoseButton {
        reply: &'static Signal<ThreadModeRawMutex, ()>,
    },
    OperateIndicator {
        led_color: LedColor,
        is_high: bool,
    },
}

#[embassy_executor::task]
async fn run_calibrator(
    spawner: Spawner,
    button: Input<'static>,
    mut ind_red: Output<'static>,
    mut ind_green: Output<'static>,
) {
    ind_red.set_high();
    while button.is_low() {
        Timer::after_millis(10).await;
    }
    ind_green.set_high();

    calib_pot_center(&button, &mut ind_red, &mut ind_green).await;
    calib_offset_zero_point(&button, &mut ind_red, &mut ind_green).await;

    spawner.spawn(run_patch_controller(button, ind_red, ind_green).unwrap());
}

async fn calib_pot_center(
    button: &Input<'static>,
    ind_red: &mut Output<'static>,
    ind_green: &mut Output<'static>,
) {
    let mut last_blink = Instant::now();
    let interval = Duration::from_millis(150);
    let mut last_button = button.get_level();
    loop {
        Timer::after_millis(10).await;
        if last_blink.elapsed() > interval {
            ind_red.toggle();
            ind_green.toggle();
            last_blink = Instant::now();
        }
        let current_button = button.get_level();
        if matches!(last_button, Level::Low) && matches!(current_button, Level::High) {
            ind_red.set_high();
            ind_green.set_low();
            let sender = get_reader_request_sender();
            sender
                .send(InputReaderRequest::CalibratePotCenter {
                    reply: &SIGNAL_REPLY,
                })
                .await;
            SIGNAL_REPLY.wait().await;
            break;
        }
        last_button = current_button;
    }
    ind_red.set_low();
    ind_green.set_low();
    for _ in 0..12 {
        ind_red.toggle();
        Timer::after_millis(70).await;
    }
}

async fn calib_offset_zero_point(
    button: &Input<'static>,
    ind_red: &mut Output<'static>,
    ind_green: &mut Output<'static>,
) {
    let request_sender = get_calib_request_sender();

    let mut low = 0x7000;
    let mut high = 0x9000;

    while low < high {
        let center = ((low as u32 + high as u32) / 2) as u16;
        request_sender
            .send(CalibRequest::SetZeroPoint(center))
            .await;

        // Wait for 1 second with blinking LEDs
        let start = Instant::now();
        let mut last_blink = start;
        let mut button_pressed = false;
        let mut last_button = button.get_level();

        while start.elapsed() < Duration::from_secs(3) {
            Timer::after_millis(10).await;
            if last_blink.elapsed() > Duration::from_millis(70) {
                ind_red.toggle();
                ind_green.toggle();
                last_blink = Instant::now();
            }
            let current_button = button.get_level();
            if matches!(last_button, Level::Low) && matches!(current_button, Level::High) {
                button_pressed = true;
                break;
            }
            last_button = current_button;
        }

        // Turn off LEDs
        ind_red.set_low();
        ind_green.set_low();

        // Adjust range based on button press
        if button_pressed {
            high = center - 1;
        } else {
            low = center + 1;
        }

        Timer::after_millis(1000).await;
    }

    request_sender.send(CalibRequest::Smash).await;
}

#[embassy_executor::task]
async fn run_patch_controller(
    button: Input<'static>,
    ind_red: Output<'static>,
    ind_green: Output<'static>,
) {
    let mut patch_controller = PatchController::new(button, ind_red, ind_green);
    patch_controller.run().await;
}

struct PatchController {
    button: Input<'static>,
    ind_red: Output<'static>,
    ind_green: Output<'static>,
}

impl PatchController {
    pub fn new(
        button: Input<'static>,
        ind_red: Output<'static>,
        ind_green: Output<'static>,
    ) -> Self {
        Self {
            button,
            ind_red,
            ind_green,
        }
    }

    pub async fn run(&mut self) {
        let request_receiver = CHANNEL_PATCH_CONTROLLER.receiver();
        loop {
            let request = request_receiver.receive().await;
            match request {
                PatchControllerRequest::DiagnoseLeds { reply } => {
                    self.diagnose_leds().await;
                    reply.signal(());
                }
                PatchControllerRequest::DiagnoseButton { reply } => {
                    self.diagnose_button().await;
                    reply.signal(());
                }
                PatchControllerRequest::OperateIndicator { led_color, is_high } => {
                    let led = match led_color {
                        LedColor::Red => &mut self.ind_red,
                        LedColor::Green => &mut self.ind_green,
                    };
                    if is_high {
                        led.set_high();
                    } else {
                        led.set_low();
                    }
                }
            };
        }
    }

    async fn blink_leds(&mut self) {
        for _ in 0..24 {
            Timer::after_millis(100).await;
            self.ind_red.toggle();
        }
        Timer::after_millis(500).await;
        for _ in 0..24 {
            Timer::after_millis(100).await;
            self.ind_green.toggle();
        }
    }

    async fn diagnose_leds(&mut self) {
        self.blink_leds().await;
    }

    async fn diagnose_button(&mut self) {
        let mut prev_button_pressed = self.button.is_low();
        let mut count = 0u32;
        loop {
            if count % 50 == 0 {
                self.ind_red.toggle();
                self.ind_green.toggle();
            }
            count += 1;
            let button_pressed = self.button.is_low();
            if button_pressed && !prev_button_pressed {
                self.ind_red.set_low();
                self.ind_green.set_low();
                return;
            }
            prev_button_pressed = button_pressed;
            Timer::after_millis(10).await;
        }
    }
}

#[embassy_executor::task]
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
    analog3::start_operation().await;
}
