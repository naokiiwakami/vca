#![no_std]
#![no_main]

mod addresses;
mod definitions;
mod vca;
// mod envelope_generator;
mod input_reader;
mod patch_controller;
mod utils;

use crate::vca::{get_name, get_uid};
use analog3::{Analog3Config, definitions::*, rng, storage};
use core::future::pending;
use defmt::debug;
use embassy_executor::Spawner;
use embassy_stm32::adc::{Adc, AdcChannel, Resolution, SampleTime};
use embassy_stm32::can::{self, Can};
use embassy_stm32::dma;
use embassy_stm32::exti::{self, ExtiInput};
use embassy_stm32::flash::{self, Blocking, Flash};
use embassy_stm32::gpio::{Input, Level, Output, Pull, Speed};
use embassy_stm32::i2c::{self, I2c, Master};
use embassy_stm32::mode::Async;
use embassy_stm32::peripherals::{self, ADC1, TIM3};
use embassy_stm32::rcc::{Hse, HseMode, Sysclk};
use embassy_stm32::time::Hertz;
use embassy_stm32::{Peripherals, bind_interrupts, interrupt};
use {defmt_rtt as _, panic_probe as _};

use crate::input_reader::AdcResources;

bind_interrupts!(struct CanIrqs {
    FDCAN1_IT0 => can::IT0InterruptHandler<peripherals::FDCAN1>;
    FDCAN1_IT1 => can::IT1InterruptHandler<peripherals::FDCAN1>;
});

bind_interrupts!(struct I2cIrqs {
    I2C1 => i2c::EventInterruptHandler<peripherals::I2C1>, i2c::ErrorInterruptHandler<peripherals::I2C1>;
    DMAMUX1_DMA1_CH4_5_6_7 => dma::InterruptHandler<peripherals::DMA1_CH4>, dma::InterruptHandler<peripherals::DMA1_CH5>;
});
bind_interrupts!(struct ExtiIrqsGate1 {
    EXTI2_3 => exti::InterruptHandler<interrupt::typelevel::EXTI2_3>;
});

bind_interrupts!(struct ExtiIrqsGate2 {
    EXTI4_15 => exti::InterruptHandler<interrupt::typelevel::EXTI4_15>;
});

async fn init() -> Peripherals {
    let mut config = embassy_stm32::Config::default();

    // configure the system clock
    config.rcc.hse = Some(Hse {
        freq: Hertz::mhz(48),
        mode: HseMode::Oscillator,
    });
    config.rcc.sys = Sysclk::Hse;

    embassy_stm32::init(config)

    // peripherals
}

struct VcaResources {
    can: Can<'static>,
    can_stb: Output<'static>,
    ind_a3_red: Output<'static>,
    ind_a3_blue: Output<'static>,
    patch_button: Input<'static>,
    patch_ind_red: Output<'static>,
    patch_ind_green: Output<'static>,
    flash: Flash<'static, Blocking>,
    i2c: I2c<'static, Async, Master>,
    adc_resources: AdcResources,
}

async fn setup_peripherals(p: Peripherals) -> VcaResources {
    // can standby controller pin
    let mut can_stb = Output::new(p.PB4, Level::High, Speed::Low);

    // disable the CAN transceiver
    can_stb.set_high();

    // A3 indicators
    let ind_a3_red = Output::new(p.PB1, Level::Low, Speed::Low);
    let ind_a3_blue = Output::new(p.PB2, Level::Low, Speed::Low);

    // patch controller
    let patch_button = Input::new(p.PC6, Pull::Up);
    let patch_ind_red = Output::new(p.PA5, Level::Low, Speed::Low);
    let patch_ind_green = Output::new(p.PA6, Level::Low, Speed::Low);

    let flash = Flash::new_blocking(p.FLASH);

    // start the CAN controller
    let can = {
        let mut can_config = can::CanConfigurator::new(p.FDCAN1, p.PB5, p.PB6, CanIrqs);
        let nominal_bitrate = 1_000_000;
        let data_bitrate = 4_000_000;
        debug!(
            "Starting CAN FD with nominal bitrate {} mbps, data bitrate {} mbps",
            nominal_bitrate / 1_000_000,
            data_bitrate / 1_000_000
        );
        can_config.set_bitrate(nominal_bitrate);
        can_config.set_fd_data_bitrate(data_bitrate, true);
        let nbrp = u16::from(can_config.config().nbtr.prescaler);
        let nseg1 = u8::from(can_config.config().nbtr.seg1);
        let nseg2 = u8::from(can_config.config().nbtr.seg2);
        let nsjw = u8::from(can_config.config().nbtr.sync_jump_width);
        debug!(
            "nbrp={}, nseg1={}, nseg2={}, nsjw={}",
            nbrp, nseg1, nseg2, nsjw
        );
        let dbrp = u16::from(can_config.config().dbtr.prescaler);
        let dseg1 = u8::from(can_config.config().dbtr.seg1);
        let dseg2 = u8::from(can_config.config().dbtr.seg2);
        let dsjw = u8::from(can_config.config().dbtr.sync_jump_width);
        debug!(
            "dbrp={}, dseg1={}, dseg2={}, dsjw={}",
            dbrp, dseg1, dseg2, dsjw
        );
        can_config.into_normal_mode()
    };

    // I2C
    let i2c = {
        let mut i2c_config = i2c::Config::default();
        i2c_config.frequency = Hertz(1_000_000);
        i2c_config.scl_pullup = true;
        i2c_config.sda_pullup = true;
        i2c_config.gpio_speed = Speed::High;

        let i2c_peri = p.I2C1;
        let scl = p.PB8;
        let sda = p.PB7;
        let tx_dma = p.DMA1_CH4;
        let rx_dma = p.DMA1_CH5;
        I2c::new(i2c_peri, scl, sda, tx_dma, rx_dma, I2cIrqs, i2c_config)
    };

    // ADC
    let mut adc = Adc::new(p.ADC1, Resolution::Bits12);
    let _vref_channel = adc.enable_vrefint();
    let dma = p.DMA1_CH1;
    let cv_depth = p.PA0;
    let offset = p.PA1;
    let adc_resources = AdcResources {
        adc,
        dma,
        cv_depth,
        offset,
    };

    VcaResources {
        can,
        can_stb,
        ind_a3_red,
        ind_a3_blue,
        patch_button,
        patch_ind_green,
        patch_ind_red,
        flash,
        i2c,
        adc_resources,
    }
}

async fn generate_rng_initial_values(adc: &mut Adc<'static, ADC1>) -> (u16, u16, u16) {
    async fn read_temp(adc: &mut Adc<'static, ADC1>) -> u16 {
        let mut temp = adc.enable_temperature();
        embassy_time::Timer::after_millis(10).await;
        let mut temp_channel = temp.degrade_adc();
        adc.blocking_read(&mut temp_channel, SampleTime::Cycles2475)
    }

    let raw1 = read_temp(adc).await;
    embassy_time::Timer::after_millis(10).await;
    let raw2 = read_temp(adc).await;
    embassy_time::Timer::after_millis(10).await;
    let raw3 = read_temp(adc).await;

    debug!(
        "RNG seeding from temperature sensor: {=u16} {=u16} {=u16}",
        raw1, raw2, raw3
    );

    (raw1, raw2, raw3)
}

#[embassy_executor::main]
async fn main(spawner: Spawner) {
    let p = init().await;
    let mut vca_resources = setup_peripherals(p).await;

    // seed the PRNG from the internal temperature sensor
    let initial_values = generate_rng_initial_values(&mut vca_resources.adc_resources.adc).await;
    rng::init(initial_values);

    // start the modules
    storage::start(spawner, vca_resources.flash).await;

    let calibration_enabled = patch_controller::start(
        spawner,
        vca_resources.patch_button,
        vca_resources.patch_ind_red,
        vca_resources.patch_ind_green,
    )
    .await;

    input_reader::start(spawner, vca_resources.adc_resources).await;

    vca::start(spawner, vca_resources.i2c, calibration_enabled).await;

    let uid = get_uid();
    let name = get_name().await;

    let a3_config = Analog3Config::new(MODULE_TYPE_AMPS_REV2, uid, name.as_str());
    analog3::start(
        a3_config,
        vca_resources.can,
        vca_resources.ind_a3_red,
        vca_resources.ind_a3_blue,
        spawner,
    )
    .await;

    // all modules have started, enable the CAN transceiver
    debug!("Enabling CAN");
    vca_resources.can_stb.set_low();

    pending::<()>().await;
}
