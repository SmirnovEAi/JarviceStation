class CommandMicrophone extends AudioWorkletProcessor {
  constructor() {
    super();
    this.samples = new Int16Array(1600);
    this.position = 0;
    this.phase = 0;
    this.total = 0;
    this.count = 0;
  }
  process(inputs) {
    for (const sample of inputs[0]?.[0] || []) {
      this.phase += 16000;
      this.total += sample;
      this.count++;
      if (this.phase < sampleRate) continue;
      this.phase -= sampleRate;
      const average = Math.max(-1, Math.min(1, this.total / this.count));
      this.samples[this.position++] = average * (average < 0 ? 32768 : 32767);
      this.total = this.count = 0;
      if (this.position === this.samples.length) {
        this.port.postMessage(this.samples, [this.samples.buffer]);
        this.samples = new Int16Array(1600);
        this.position = 0;
      }
    }
    return true;
  }
}
registerProcessor("command-microphone", CommandMicrophone);
