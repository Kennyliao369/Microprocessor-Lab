use std::{
    fs::{self, File, OpenOptions},
    io::Write,
};

use anyhow::Result;

pub struct Led {
    #[allow(dead_code)]
    gpio: u32,
    value_file: File,
}

impl Led {
    pub fn new(gpio: u32) -> Result<Self> {
        // 掛載
        let gpio_dir = format!("/sys/class/gpio/gpio{gpio}");
        if !fs::exists(gpio_dir)? {
            let export_path = "/sys/class/gpio/export";
            let mut file = OpenOptions::new().write(true).open(export_path)?;
            file.write_all(gpio.to_string().as_bytes())?;
        }

        // 設定模式
        let direction_path = format!("/sys/class/gpio/gpio{gpio}/direction");
        let mut file = OpenOptions::new().write(true).open(direction_path)?;
        file.write_all(b"out")?;

        //預先開檔
        let value_path = format!("/sys/class/gpio/gpio{gpio}/value");
        let value_file = OpenOptions::new().write(true).open(value_path)?;

        Ok(Led { gpio, value_file })
    }

    pub fn on(&self) -> Result<()> {
        (&self.value_file).write_all(b"1")?;
        Ok(())
    }

    pub fn off(&self) -> Result<()> {
        (&self.value_file).write_all(b"0")?;
        Ok(())
    }

    pub fn set(&self, state: bool) -> Result<()> {
        if state { self.on() } else { self.off() }
    }
}

// 不實作 Drop 卸載
