use std::{
    io::{self, Write},
    sync::{Mutex, mpsc},
    thread,
    time::{Duration, Instant},
};
mod mcp3008;
use mcp3008::MCP3008;
mod led;
use led::Led;

const THRESHOLD: u16 = 512;
const TARGET_COUNT: u32 = 10_000;
const BAR_WIDTH: usize = 30;

static ADC_VALUE: Mutex<Option<u16>> = Mutex::new(None);

fn main() {
    let counter_result = thread::scope(|s| {
        let (sender, receiver) = mpsc::channel::<()>();

        s.spawn(move || {
            // 如果 panic 的話 handle_b 會死等
            let mcp3008 = MCP3008::new("/dev/spidev3.0").unwrap();
            while let Err(mpsc::TryRecvError::Empty) = receiver.try_recv() {
                *ADC_VALUE.lock().unwrap() = Some(mcp3008.read_adc().unwrap());
                thread::sleep(Duration::from_millis(50));
            }
        });

        let handle_b = s.spawn(move || {
            // pin: 13
            let led = Led::new(255).unwrap();
            let mut last_toggle = Instant::now();
            let mut led_state = false;
            let mut counter: u32 = 0;

            loop {
                let adc_value = *ADC_VALUE.lock().unwrap();

                // 看看有沒有值了
                let Some(value) = adc_value else {
                    thread::sleep(Duration::from_millis(20));
                    continue;
                };

                let bright = value < THRESHOLD;

                // 亮就累加
                if bright {
                    for _ in 0..100 {
                        counter += 1;
                    }
                }

                // 計算閃爍間隔
                let interval = if bright {
                    Duration::from_millis(500)
                } else {
                    Duration::from_secs(2)
                };

                // 到了間隔就切換狀態
                if last_toggle.elapsed() >= interval {
                    led_state = !led_state;
                    led.set(led_state).unwrap();
                    last_toggle = Instant::now();
                }

                // 印出進度條
                let percent = counter * 100 / TARGET_COUNT;
                let filled = BAR_WIDTH * counter as usize / TARGET_COUNT as usize;
                print!(
                    "\r{:<8} [{}{}] {:>4}%",
                    if bright { "running" } else { "paused" },
                    "#".repeat(filled),
                    " ".repeat(BAR_WIDTH - filled),
                    percent
                );
                io::stdout().flush().unwrap();

                // 累加超過就停止
                if counter >= TARGET_COUNT {
                    led.off().unwrap();
                    drop(sender);
                    println!();
                    break;
                }

                // 等待防止空轉
                thread::sleep(Duration::from_millis(20));
            }

            counter
        });

        handle_b.join().unwrap()
    });

    println!("Counter = {counter_result}");
}
