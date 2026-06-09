const controls = {
  mode: document.querySelector("#mode"),
  temperature: document.querySelector("#temperature"),
  fan: document.querySelector("#fan"),
  swingVertical: document.querySelector("#swingVertical"),
  swingHorizontal: document.querySelector("#swingHorizontal"),
  econo: document.querySelector("#econo"),
  powerful: document.querySelector("#powerful"),
  comfort: document.querySelector("#comfort"),
  outdoorSilent: document.querySelector("#outdoorSilent"),
  ecoSensing: document.querySelector("#ecoSensing"),
  time: document.querySelector("#time"),
  timerOnEnabled: document.querySelector("#timerOnEnabled"),
  timerOn: document.querySelector("#timerOn"),
  timerOffEnabled: document.querySelector("#timerOffEnabled"),
  timerOff: document.querySelector("#timerOff"),
};

const statusEl = document.querySelector("#status");
const summaryEl = document.querySelector("#summary");

let currentState = null;

function setStatus(text, kind = "") {
  statusEl.textContent = text;
  statusEl.className = `status ${kind}`.trim();
}

function minutesToTime(minutes) {
  const hour = Math.floor(minutes / 60).toString().padStart(2, "0");
  const minute = (minutes % 60).toString().padStart(2, "0");
  return `${hour}:${minute}`;
}

function timeToMinutes(value) {
  if (!value || !value.includes(":")) {
    return 0;
  }

  const [hour, minute] = value.split(":").map((part) => Number.parseInt(part, 10));
  if (Number.isNaN(hour) || Number.isNaN(minute)) {
    return 0;
  }

  return Math.max(0, Math.min(1439, hour * 60 + minute));
}

async function request(path, options = {}) {
  const response = await fetch(path, {
    headers: {
      "Content-Type": "application/json",
    },
    ...options,
  });

  if (!response.ok) {
    throw new Error(await response.text());
  }

  return response.json();
}

function render(state) {
  currentState = state;

  controls.mode.value = state.mode;
  controls.temperature.value = state.temperature;
  controls.fan.value = state.fan;
  controls.swingVertical.checked = state.swingVertical;
  controls.swingHorizontal.checked = state.swingHorizontal;
  controls.econo.checked = state.econo;
  controls.powerful.checked = state.powerful;
  controls.comfort.checked = state.comfort;
  controls.outdoorSilent.checked = state.outdoorSilent;
  controls.ecoSensing.checked = state.ecoSensing;
  controls.time.value = minutesToTime(state.timeMinutes);
  controls.timerOnEnabled.checked = state.timerOnEnabled;
  controls.timerOn.value = minutesToTime(state.timerOnMinutes);
  controls.timerOffEnabled.checked = state.timerOffEnabled;
  controls.timerOff.value = minutesToTime(state.timerOffMinutes);

  const power = state.power ? "ON" : "OFF";
  summaryEl.textContent = `${power} | ${state.mode.toUpperCase()} | ${state.temperature} C | fan ${state.fan}`;
}

function collectState(send = true) {
  return {
    send,
    power: currentState ? currentState.power : true,
    mode: controls.mode.value,
    temperature: Number.parseInt(controls.temperature.value, 10),
    fan: controls.fan.value,
    swingVertical: controls.swingVertical.checked,
    swingHorizontal: controls.swingHorizontal.checked,
    econo: controls.econo.checked,
    powerful: controls.powerful.checked,
    comfort: controls.comfort.checked,
    outdoorSilent: controls.outdoorSilent.checked,
    ecoSensing: controls.ecoSensing.checked,
    timeMinutes: timeToMinutes(controls.time.value),
    timerOnEnabled: controls.timerOnEnabled.checked,
    timerOnMinutes: timeToMinutes(controls.timerOn.value),
    timerOffEnabled: controls.timerOffEnabled.checked,
    timerOffMinutes: timeToMinutes(controls.timerOff.value),
  };
}

async function refresh() {
  setStatus("Sync");
  const state = await request("/api/state");
  render(state);
  setStatus("Ready", "ok");
}

async function applyPatch(patch) {
  setStatus("Send");
  const state = await request("/api/state", {
    method: "POST",
    body: JSON.stringify(patch),
  });
  render(state);
  setStatus("Sent", "ok");
}

async function sendCurrent() {
  setStatus("Send");
  const state = await request("/api/send", { method: "POST", body: "{}" });
  render(state);
  setStatus("Sent", "ok");
}

function handleError(error) {
  console.error(error);
  setStatus("Error", "error");
}

document.querySelector("#powerOn").addEventListener("click", () => {
  applyPatch({ power: true }).catch(handleError);
});

document.querySelector("#powerOff").addEventListener("click", () => {
  applyPatch({ power: false }).catch(handleError);
});

document.querySelector("#send").addEventListener("click", () => {
  sendCurrent().catch(handleError);
});

document.querySelector("#apply").addEventListener("click", () => {
  applyPatch(collectState(true)).catch(handleError);
});

document.querySelector("#refresh").addEventListener("click", () => {
  refresh().catch(handleError);
});

document.querySelector("#tempDown").addEventListener("click", () => {
  controls.temperature.value = Math.max(10, Number.parseInt(controls.temperature.value, 10) - 1);
});

document.querySelector("#tempUp").addEventListener("click", () => {
  controls.temperature.value = Math.min(30, Number.parseInt(controls.temperature.value, 10) + 1);
});

refresh().catch(handleError);
