use analog3::{
    definitions::{A3_PROP_ID_NAME, MAX_PROP_VECTOR_LENGTH, Value},
    property::{PropRequest, Property},
};
use embassy_futures::select::{Either, select};

use crate::input_reader::{InputReaderInfo, get_reader_info_receiver};

static mut CONFIG_DATA: ConfigData = ConfigData::new();

struct ConfigData {
    pub cv_depth: u16,
    pub offset: i16,
}

impl ConfigData {
    pub const fn new() -> Self {
        Self {
            cv_depth: 0,
            offset: 0,
        }
    }
}

#[embassy_executor::task]
pub async fn run_config() {
    let mut config = VcaConfig::new();
    let prop_request_receiver = analog3::get_prop_request_receiver();
    let mut reader_info_receiver = get_reader_info_receiver().await;
    loop {
        match select(
            prop_request_receiver.receive(),
            reader_info_receiver.changed(),
        )
        .await
        {
            Either::First(request) => config.handle_request(request),
            Either::Second(reader_info) => config.translate(reader_info),
        }
        let request = prop_request_receiver.receive().await;
        config.handle_request(request);
    }
}

// Getters to the ConfigData members ////////////////////

#[inline(always)]
fn get_cv_depth() -> u16 {
    unsafe { CONFIG_DATA.cv_depth }
}

#[inline(always)]
fn get_offset() -> i16 {
    unsafe { CONFIG_DATA.offset }
}

#[derive(Clone)]
#[repr(u8)]
enum VcaProperty {
    CvDepth = 3,
    Offset = 4,
}

impl TryFrom<u8> for VcaProperty {
    type Error = ();

    fn try_from(value: u8) -> Result<Self, Self::Error> {
        match value {
            3 => Ok(Self::CvDepth),
            4 => Ok(Self::Offset),
            _ => Err(()),
        }
    }
}

pub struct VcaConfig {}

impl VcaConfig {
    const PROPS: [VcaProperty; 2] = [VcaProperty::CvDepth, VcaProperty::Offset];

    pub fn new() -> Self {
        Self {}
    }

    #[inline(always)]
    pub fn cv_depth(&self) -> u16 {
        get_cv_depth()
    }

    #[inline]
    pub fn set_cv_depth(&self, value: u16) {
        unsafe {
            CONFIG_DATA.cv_depth = value;
        }
    }

    #[inline(always)]
    pub fn offset(&self) -> i16 {
        get_offset()
    }

    #[inline(always)]
    pub fn set_offset(&self, value: i16) {
        unsafe {
            CONFIG_DATA.offset = value;
        }
    }
    /// Handles a prop request
    pub fn handle_request(&mut self, prop_request: PropRequest) {
        match prop_request {
            PropRequest::GetNumProperties { reply } => {
                reply.signal(Some(Property::new(0, Value::U8(Self::PROPS.len() as u8))));
            }
            PropRequest::GetProperty { index, reply } => {
                let property = self.get_property(index as usize);
                reply.signal(property);
            }
            PropRequest::SetProperty {
                prop_id,
                length,
                value,
            } => {
                let prop = VcaProperty::try_from(prop_id).unwrap();
                match prop {
                    VcaProperty::CvDepth => {}
                    VcaProperty::Offset => {}
                }
            }
        }
    }

    fn get_property(&self, index: usize) -> Option<Property> {
        if index >= Self::PROPS.len() {
            return None;
        }
        let prop = &Self::PROPS[index];
        let prop_id = prop.clone() as u8;
        let value = match prop {
            VcaProperty::CvDepth => Value::U16(self.cv_depth()),
            VcaProperty::Offset => Value::I16(self.offset()),
        };
        Some(Property::new(prop_id, value))
    }

    /// Translates data from the input reader into the config values.
    pub fn translate(&mut self, reader_info: InputReaderInfo) {
        defmt::trace!(
            "cv_depth: {:#x}, offset: {}",
            reader_info.cv_depth,
            reader_info.offset
        );
        self.set_cv_depth(reader_info.cv_depth);
        self.set_offset(reader_info.offset);
    }
}

pub struct ConfigReader;

impl ConfigReader {
    pub fn new() -> Self {
        Self {}
    }

    #[inline(always)]
    pub fn cv_depth(&self) -> u16 {
        get_cv_depth()
    }

    #[inline(always)]
    pub fn offset(&self) -> i16 {
        get_offset()
    }
}
