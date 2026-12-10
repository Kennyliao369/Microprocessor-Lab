use std::{
    sync::mpsc::{self, RecvTimeoutError},
    thread,
    time::Duration,
};

use crate::led::Led;

mod led;

const THREAD_NUM: usize = 4;

fn main() -> anyhow::Result<()> {
    let (sender, receiver) = mpsc::channel::<()>();

    // led 線程
    let led_handle = thread::spawn(move || -> anyhow::Result<()> {
        // pin: 15
        let led = Led::new(255)?;
        let mut state = false;
        while let Err(RecvTimeoutError::Timeout) = receiver.recv_timeout(Duration::from_millis(500))
        {
            state = !state;
            led.set(state)?;
        }

        led.on()?;

        Ok(())
    });

    // 跑太快了，看不出差別，所以多跑幾次
    let mut sum = 0;
    for _ in 0..20000 {
        sum = parallel_summation(1, 50_000_000);
    }

    drop(sender);
    led_handle.join().unwrap()?;

    println!("Finish calculating {sum}");

    Ok(())
}

fn parallel_summation(start: u64, end: u64) -> u64 {
    assert!(
        start <= end,
        "start ({start}) must be less then end ({end})"
    );

    let len = end - start + 1;
    let handles: Vec<_> = (0..THREAD_NUM)
        .map(|i| {
            let s = start + len * i as u64 / THREAD_NUM as u64;
            let e = start + len * (1 + i as u64) / THREAD_NUM as u64;
            thread::spawn(move || (s..e).sum::<u64>())
        })
        .collect();
    handles.into_iter().map(|h| h.join().unwrap()).sum()
}
