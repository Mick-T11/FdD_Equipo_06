#pragma once
#include <Arduino.h>

const char SPECTRUM_JS[] PROGMEM = R"JS(
"use strict";

function fftInPlace(real, imaginary) {
  const length = real.length;
  for (let from = 1, to = 0; from < length; from++) {
    let bit = length >> 1;
    for (; to & bit; bit >>= 1) to ^= bit;
    to ^= bit;
    if (to > from) [real[from], real[to]] = [real[to], real[from]];
  }
  for (let size = 2; size <= length; size *= 2) {
    const half = size / 2;
    const rotation = -2 * Math.PI / size;
    const stepReal = Math.cos(rotation);
    const stepImaginary = Math.sin(rotation);
    for (let block = 0; block < length; block += size) {
      let phaseReal = 1;
      let phaseImaginary = 0;
      for (let index = block; index < block + half; index++) {
        const pair = index + half;
        const pairReal = phaseReal * real[pair] - phaseImaginary * imaginary[pair];
        const pairImaginary = phaseReal * imaginary[pair] + phaseImaginary * real[pair];
        real[pair] = real[index] - pairReal;
        imaginary[pair] = imaginary[index] - pairImaginary;
        real[index] += pairReal;
        imaginary[index] += pairImaginary;
        const nextPhaseReal = phaseReal * stepReal - phaseImaginary * stepImaginary;
        phaseImaginary = phaseReal * stepImaginary + phaseImaginary * stepReal;
        phaseReal = nextPhaseReal;
      }
    }
  }
}

function accelerationSpectrum(samples, sampleRate) {
  if (Object.prototype.toString.call(samples) !== "[object Int16Array]") return {error: "invalid"};
  const length = samples.length / 3;
  if (!Number.isInteger(length) || length < 256 || length > 8192 || (length & (length - 1)) ||
      !Number.isFinite(sampleRate) || sampleRate <= 0) {
    return {error: "invalid"};
  }

  const center = (length - 1) / 2;
  const centerSquareSum = length * (length * length - 1) / 12;
  const hann = new Float64Array(length);
  let windowSquareSum = 0;
  for (let i = 0; i < length; i++) {
    hann[i] = (1 - Math.cos(2 * Math.PI * i / (length - 1))) / 2;
    windowSquareSum += hann[i] * hann[i];
  }
  const real = new Float64Array(length);
  const imaginary = new Float64Array(length);
  const power = new Float64Array(length / 2 + 1);
  const means = new Float64Array(3);
  const slopes = new Float64Array(3);
  for (let axis = 0; axis < 3; axis++) {
    let sum = 0;
    let covariance = 0;
    for (let i = 0; i < length; i++) {
      const value = samples[3 * i + axis];
      if (value <= -32760 || value >= 32760) return {error: "clipped"};
      sum += value;
      covariance += (i - center) * value;
    }
    means[axis] = sum / length;
    slopes[axis] = covariance / centerSquareSum;
    for (let i = 0; i < length; i++) {
      real[i] = (samples[3 * i + axis] - means[axis] - slopes[axis] * (i - center)) * hann[i];
    }
    imaginary.fill(0);
    fftInPlace(real, imaginary);
    for (let i = 0; i < power.length; i++) {
      power[i] += real[i] * real[i] + imaginary[i] * imaginary[i];
    }
  }
  return {samples, sampleRate, length, center, means, slopes, power, windowSquareSum,
    spacing: sampleRate / length};
}

function estimateBand(spectrum, {minHz, maxHz}, allowNarrowBand = false) {
  const empty = (reason, rmsG = null) => ({hz: null, rmsG, reason});
  if (spectrum.error) return empty(spectrum.error);
  const {samples, sampleRate, length, center, means, slopes, power, spacing, windowSquareSum} = spectrum;
  if (!Number.isFinite(minHz) || !Number.isFinite(maxHz) ||
      minHz <= 0 || maxHz <= minHz || sampleRate <= 2 * maxHz) return empty("invalid");
  const firstBin = Math.max(1, Math.ceil(minHz / spacing));
  const lastBin = Math.min(length / 2 - 1, Math.floor(maxHz / spacing));
  if (minHz < 2 * spacing || lastBin - firstBin < (allowNarrowBand ? 3 : 4)) return empty("invalid");
  const bandPower = power.slice(firstBin, lastBin + 1);
  const energy = bandPower.reduce((sum, value) => sum + value, 0);
  const rmsG = Math.sqrt(2 * energy / (length * windowSquareSum)) / 8192;
  if (rmsG < 0.004) return empty("weak", rmsG);

  // Include the adjacent bins so that a peak at a band edge can be interpolated.
  let peak = 0;
  let frequency = 0;
  const bandEdgeTolerance = 0.025 * spacing;
  for (let bin = Math.max(1, firstBin - 1); bin <= Math.min(power.length - 2, lastBin + 1); bin++) {
    if (power[bin] <= power[peak] || power[bin] < power[bin - 1] || power[bin] <= power[bin + 1]) continue;
    const a = Math.log(Math.max(power[bin - 1], Number.MIN_VALUE));
    const b = Math.log(power[bin]);
    const c = Math.log(Math.max(power[bin + 1], Number.MIN_VALUE));
    const offset = 0.5 * (a - c) / (a - 2 * b + c);
    const estimateHz = (bin + offset) * spacing;
    if (estimateHz >= minHz - bandEdgeTolerance && estimateHz <= maxHz + bandEdgeTolerance) {
      peak = bin;
      frequency = Math.min(maxHz, Math.max(minHz, estimateHz));
    }
  }
  if (!peak) return empty("weak", rmsG);

  let peakEnergy = 0;
  for (let bin = Math.max(firstBin, peak - 1); bin <= Math.min(lastBin, peak + 1); bin++) {
    peakEnergy += power[bin];
  }
  bandPower.sort();
  // Use a lower percentile for short bands, where the peak occupies much of the band.
  const noiseFloor = bandPower[Math.floor(bandPower.length / (allowNarrowBand ? 4 : 2))];
  if (peakEnergy < 0.30 * energy || power[peak] < 7 * noiseFloor) return empty("unstable", rmsG);

  // A sustained sinusoid projects coherently onto both halves of the frame.
  // Reject short disturbances and changing frequencies instead of reporting an arbitrary maximum.
  const half = length / 2;
  const projection = [new Float64Array(6), new Float64Array(6)];
  for (let i = 0; i < length; i++) {
    const weight = (1 - Math.cos(2 * Math.PI * (i % half) / (half - 1))) / 2;
    const phase = 2 * Math.PI * frequency * i / sampleRate;
    const re = weight * Math.cos(phase);
    const im = weight * Math.sin(phase);
    const part = projection[i < half ? 0 : 1];
    for (let axis = 0; axis < 3; axis++) {
      const value = samples[3 * i + axis] - means[axis] - slopes[axis] * (i - center);
      part[2 * axis] += value * re;
      part[2 * axis + 1] += value * im;
    }
  }
  let firstPower = 0;
  let secondPower = 0;
  let agreement = 0;
  for (let i = 0; i < 6; i++) {
    const first = projection[0][i];
    const second = projection[1][i];
    firstPower += first * first;
    secondPower += second * second;
    agreement += first * second;
  }
  if (firstPower + secondPower < 0.14 * power[peak] ||
      Math.min(firstPower, secondPower) < 0.15 * Math.max(firstPower, secondPower) ||
      agreement < 0.25 * Math.sqrt(firstPower * secondPower)) {
    return empty("unstable", rmsG);
  }
  return {hz: frequency, rmsG, reason: "ok"};
}

function estimateVibration(samples, sampleRate, band = {}) {
  return estimateBand(accelerationSpectrum(samples, sampleRate), band);
}

function sumBandEnergy({power, spacing}, minHz, maxHz) {
  const start = Math.max(1, Math.ceil(minHz / spacing));
  const end = Math.min(power.length - 2, Math.floor(maxHz / spacing));
  let energy = 0;
  for (let bin = start; bin <= end; bin++) energy += power[bin];
  return energy;
}

// Exploratory reporting only. A measured peak and the low-frequency veto do not
// establish the origin of the motion, whether a person is walking, or clinical status.
function evaluateMotion(samples, sampleRate) {
  const spectrum = accelerationSpectrum(samples, sampleRate);
  const motion = estimateBand(spectrum, {minHz: 2, maxHz: 12});
  const {hz, rmsG} = motion;
  const result = (reason, gaitHz = null) => ({reason, hz, gaitHz, rmsG});
  if (motion.reason === "invalid" || motion.reason === "clipped") return result(motion.reason);
  if (spectrum.spacing > 0.5) return result("uncertain");

  const slowPower = sumBandEnergy(spectrum, 0.5, 3.25);
  const slowRmsG = Math.sqrt(2 * slowPower / (spectrum.length * spectrum.windowSquareSum)) / 8192;
  if (slowRmsG >= Math.max(0.010, 0.22 * rmsG)) {
    // The upper edge leaves enough neighboring bins to localize a ~3 Hz peak.
    const slow = estimateBand(spectrum, {minHz: 1, maxHz: 3.4}, true);
    if (slow.hz !== null && slow.hz <= 3.2) return result("gait_like", slow.hz);
    return result("uncertain");
  }
  if (motion.reason === "weak") return result("weak");
  if (hz === null) return result("uncertain");

  // Sum neighboring bins with the selected peak to allow for the Hann main lobe,
  // but require it to account for most motion energy before labeling a candidate.
  const centerBin = Math.round(hz / spectrum.spacing);
  const power = spectrum.power;
  const peakEnergy = power[centerBin - 1] + power[centerBin] + power[centerBin + 1];
  const movementEnergy = sumBandEnergy(spectrum, 2, 12);
  if (peakEnergy < 0.72 * movementEnergy) return result("uncertain");
  return result(hz >= 4 && hz <= 6 ? "candidate" : "outside_band");
}
)JS";
