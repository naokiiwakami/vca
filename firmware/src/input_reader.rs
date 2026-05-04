use analog3::{
    definitions::Value,
    storage::{self, load_u16},
};
use defmt::{self, debug};
use embassy_executor::Spawner;
use embassy_futures::select::{Either, select};
use embassy_stm32::{
    Peri,
    adc::{Adc, SampleTime},
    dma,
    flash::Error,
    peripherals::*,
};
use embassy_stm32::{adc::AdcChannel, bind_interrupts};
use embassy_sync::{
    blocking_mutex::raw::ThreadModeRawMutex,
    channel::{self, Channel},
    signal::Signal,
    watch::{self, Watch},
};
use embassy_time::Timer;

use crate::{addresses::ADDR_OFFSET_POT_CENTER, definitions::Reply};

bind_interrupts!(struct Irqs {
    DMA1_CHANNEL1 => dma::InterruptHandler<DMA1_CH1>;
});

// communications ///////////////////////////////
static WATCH_READER: Watch<ThreadModeRawMutex, InputReaderInfo, 2> = Watch::new();
static CHANNEL_REQUEST: Channel<ThreadModeRawMutex, InputReaderRequest, 2> = Channel::new();
static SIGNAL_STORAGE: Signal<ThreadModeRawMutex, Result<Value, Error>> = Signal::new();

// constants ////////////////////////////////////
const DEFAULT_OFFSET_ZERO_POINT: u16 = 0x8000;

/// ADC resources
pub struct AdcResources {
    pub adc: Adc<'static, ADC1>,
    pub dma: Peri<'static, DMA1_CH1>,

    pub cv_depth: Peri<'static, PA0>,
    pub offset: Peri<'static, PA1>,
}

#[derive(Clone)]
pub struct CvInfo {
    pub cv_a: i16,
    pub cv_b: i16,
}

#[derive(Clone)]
pub struct InputReaderInfo {
    pub cv_depth: u16,
    pub offset: i16,
}

impl InputReaderInfo {
    /// create a blank info
    pub fn new() -> Self {
        Self {
            cv_depth: 0,
            offset: 0,
        }
    }
}

pub enum InputReaderRequest {
    CalibratePotCenter {
        reply: &'static Signal<ThreadModeRawMutex, Reply>,
    },
}

pub async fn start(spawner: Spawner, resources: AdcResources) {
    let mut input_reader = InputReader::new(resources);
    input_reader.load_offset_zero_point().await;
    spawner.spawn(run_input_reader(input_reader).unwrap());
}

#[inline]
async fn get_change_receiver<T>(
    watch: &'static Watch<ThreadModeRawMutex, T, 2>,
) -> watch::Receiver<'static, ThreadModeRawMutex, T, 2>
where
    T: Clone,
{
    let mut sleep_millis = 1;
    loop {
        if let Some(receiver) = watch.receiver() {
            return receiver;
        }
        // exponential back off
        Timer::after_millis(sleep_millis).await;
        sleep_millis *= 2;
    }
}

pub async fn get_reader_info_receiver()
-> watch::Receiver<'static, ThreadModeRawMutex, InputReaderInfo, 2> {
    get_change_receiver(&WATCH_READER).await
}

pub fn get_reader_request_sender()
-> channel::Sender<'static, ThreadModeRawMutex, InputReaderRequest, 2> {
    CHANNEL_REQUEST.sender()
}

#[embassy_executor::task]
async fn run_input_reader(mut input_reader: InputReader) {
    input_reader.run().await;
}

struct InputReader {
    // peripherals
    resources: AdcResources,

    /// current offset value
    offset: u16,
    /// smashed offset zero value
    offset_zero_point: u16,
}

impl InputReader {
    pub fn new(resources: AdcResources) -> Self {
        Self {
            resources,
            offset: DEFAULT_OFFSET_ZERO_POINT,
            offset_zero_point: DEFAULT_OFFSET_ZERO_POINT,
        }
    }

    pub async fn run(&mut self) {
        let request_receiver = CHANNEL_REQUEST.receiver();
        let mut reader_info_sender = WATCH_READER.sender();
        loop {
            match select(Timer::after_millis(1), request_receiver.receive()).await {
                Either::First(()) => {}
                Either::Second(request) => match request {
                    InputReaderRequest::CalibratePotCenter { reply } => {
                        self.calibrate_offset_zero_point().await;
                        reply.signal(Reply::Void);
                    }
                },
            }
            self.regular_reading(&mut reader_info_sender).await;
        }
    }

    async fn regular_reading(
        &mut self,
        reader_info_sender: &mut watch::Sender<'_, ThreadModeRawMutex, InputReaderInfo, 2>,
    ) {
        let (cv_depth, offset) = self.run_adc().await;
        reader_info_sender.send(InputReaderInfo { cv_depth, offset });
    }

    async fn run_adc(&mut self) -> (u16, i16) {
        // run ADC
        let mut buffer = [0u16; 2];
        let mut cv_depth = self.resources.cv_depth.degrade_adc();
        let mut offset = self.resources.offset.degrade_adc();
        let sequence = [
            (&mut cv_depth, SampleTime::Cycles2475),
            (&mut offset, SampleTime::Cycles2475),
        ]
        .into_iter();
        self.resources
            .adc
            .read(
                self.resources.dma.reborrow(),
                Irqs,
                sequence,
                None,
                &mut buffer,
            )
            .await;

        // The ADC pins pick up noise so their values do not drop to zero at the bottoms.
        // It causes noticeable slight level at the edge of the configuration.
        // We subtract 4 from the original value to mitigate this problem.
        let cv_depth = if buffer[0] >= 4 {
            (buffer[0] - 4) << 4
        } else {
            0
        };

        self.offset = buffer[1] << 4;

        let offset = (self.offset as i32 - self.offset_zero_point as i32)
            .clamp(i16::MIN as i32, i16::MAX as i32) as i16;

        // debug!("cv_depth={:#x}, offset={}", cv_depth, offset);
        (cv_depth, offset)
    }

    async fn calibrate_offset_zero_point(&mut self) {
        self.offset_zero_point = DEFAULT_OFFSET_ZERO_POINT;
        let mut acc: i32 = 0;
        for _ in 0..16 {
            let (_cv_depth, offset) = self.run_adc().await;
            acc += offset as i32;
            Timer::after_millis(100).await;
        }
        let zero_point = ((acc / 16) + DEFAULT_OFFSET_ZERO_POINT as i32) as u16;
        self.offset_zero_point = zero_point;
        self.save_offset_zero_point().await;
    }

    pub async fn load_offset_zero_point(&mut self) {
        let zero_point = load_u16(ADDR_OFFSET_POT_CENTER, &SIGNAL_STORAGE).await;
        self.offset_zero_point = if zero_point == u16::MAX {
            DEFAULT_OFFSET_ZERO_POINT
        } else {
            zero_point
        };
    }

    async fn save_offset_zero_point(&mut self) {
        storage::save(
            ADDR_OFFSET_POT_CENTER,
            Value::U16(self.offset_zero_point),
            &SIGNAL_STORAGE,
        )
        .await
        .unwrap();
    }
}
