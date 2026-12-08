# Signals and sampling

A continuous signal $x(t)$ is sampled at frequency $f_s$ with a sampling interval of $T_s = 1/f_s$. The resulting sequence is $x[n] = x(nT_s)$.

## Discrete Fourier transform

For a sequence of length $N$, the complex amplitude at frequency bin $k$ is

$$
X[k] = \sum_{n=0}^{N-1} x[n]\,e^{-2\pi i kn/N}
$$

| Parameter | Symbol | Example |
| --- | --- | ---: |
| Sampling frequency | $f_s$ | 48 kHz |
| Frame length | $N$ | 1024 |
| Bin spacing | $f_s/N$ | 46.875 Hz |

> Increasing the frame length resolves frequencies that are closer together, but requires a longer observation window.

## Checks

- [x] Verify the sampling interval
- [ ] Compare spectra for two frame lengths

```rust
let sample_rate = 48_000.0;
let resolution = sample_rate / 1024.0;
```
