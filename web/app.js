"use strict";

const byId = (id) => document.getElementById(id);
const PIPS = { 0: [], 1: [5], 2: [1, 9], 3: [1, 5, 9], 4: [1, 3, 7, 9], 5: [1, 3, 5, 7, 9], 6: [1, 3, 4, 6, 7, 9] };
const TYPE_NAMES = { start: "Start", corner: "Rest", economy: "Economy", standard: "Standard", luxury: "Luxury" };

let state = { phase: "none" };
let paused = false;
let busy = false;
let selected = null;
let timer = 0;

function el(tag, className, text) {
  const node = document.createElement(tag);
  if (className) node.className = className;
  if (text !== undefined) node.textContent = text;
  return node;
}

function button(text, onClick, primary) {
  const node = el("button", primary ? "primary" : "", text);
  node.type = "button";
  node.disabled = busy;
  node.addEventListener("click", onClick);
  return node;
}

const florins = (n) => `${n} florin${n === 1 ? "" : "s"}`;
const isHumanTurn = () => state.players[state.current].human;

// Square 0 is the bottom right corner; play runs left, up, right and down.
function gridPosition(index) {
  const side = Math.floor(index / 7);
  const step = index % 7;
  return [[8, 8 - step], [8 - step, 1], [1, 1 + step], [1 + step, 8]][side];
}

async function request(path, params) {
  const options = params && {
    method: "POST",
    headers: { "X-Florin-Trust": "1" },
    body: new URLSearchParams(params),
  };
  const response = await fetch(path, options);
  const body = await response.json();
  if (body.error) throw new Error(body.error);
  return body;
}

async function move(path, params = {}) {
  if (busy) return;
  busy = true;
  clearTimeout(timer);
  for (const node of byId("actions").children) node.disabled = true;
  let problem = "";
  try {
    state = await request(path, { version: state.version, ...params });
  } catch (error) {
    problem = error instanceof TypeError ? "The game program is not running any more." : error.message;
  }
  busy = false;
  if (problem) {
    showProblem(problem);
    return;
  }
  render();
  scheduleComputer();
}

function showProblem(text) {
  byId("message").textContent = text;
  byId("actions").replaceChildren(button("Try again", load, true));
}

function scheduleComputer() {
  clearTimeout(timer);
  const waiting = state.phase === "roll" && !isHumanTurn();
  if (!waiting || paused || busy || document.querySelector("dialog[open]")) return;
  timer = setTimeout(() => move("/api/cpu"), Number(byId("speed").value));
}

function renderBoard() {
  const board = byId("board");
  board.querySelectorAll(".square").forEach((node) => node.remove());
  const focus = state.players[state.current].position;
  state.squares.forEach((square, index) => {
    const node = el("button", `square ${square.type}`);
    node.type = "button";
    const [row, column] = gridPosition(index);
    node.style.gridArea = `${row} / ${column}`;
    if (square.owner !== null) node.classList.add("owned", `p${square.owner}`);
    if (index === focus && state.phase !== "over") node.classList.add("here");

    if (square.price > 0) {
      const strip = el("span", "strip");
      if (square.building > 0) strip.append(el("i", square.building === 1 ? "house" : "hotel"));
      node.append(strip);
    }
    const label = el("span", "label");
    label.append(el("b", "", square.price > 0 ? square.name : TYPE_NAMES[square.type]));
    const detail = square.price === 0 ? square.name : square.owner === null ? square.price : `rent ${square.rent}`;
    label.append(el("span", "", detail));
    node.append(label);

    const tokens = el("span", "tokens");
    const visitors = [];
    state.players.forEach((player, id) => {
      if (player.bankrupt || player.position !== index) return;
      tokens.append(token(id));
      visitors.push(player.name);
    });
    node.append(tokens);

    const owner = square.owner === null ? "" : `, owned by ${state.players[square.owner].name}`;
    const here = visitors.length ? `, here: ${visitors.join(", ")}` : "";
    node.setAttribute("aria-label", `${square.name}, ${TYPE_NAMES[square.type]}${owner}${here}`);
    node.addEventListener("click", () => {
      selected = selected === index ? null : index;
      renderCard();
    });
    board.append(node);
  });
}

function token(id) {
  const player = state.players[id];
  return el("span", `token p${id}`, player.human ? [...player.name][0].toUpperCase() : player.name.slice(-1));
}

function renderCard() {
  const card = byId("card");
  const deciding = state.phase === "buy" || state.phase === "build";
  const index = selected !== null ? selected : deciding ? state.players[state.current].position : null;
  card.hidden = index === null || state.squares[index].price === 0;
  if (card.hidden) return;
  const square = state.squares[index];
  const rows = [
    ["Price", square.price],
    ["Rent, empty", square.rents[0]],
    ["House", `${square.housePrice}, rent ${square.rents[1]}`],
    ["Hotel", `${square.hotelPrice}, rent ${square.rents[2]}`],
    ["Owner", square.owner === null ? "Free" : state.players[square.owner].name],
  ];
  const list = el("dl");
  for (const [name, value] of rows) list.append(el("dt", "", name), el("dd", "", value));
  card.replaceChildren(el("h3", "", `${square.name}, ${TYPE_NAMES[square.type]}`), list);
}

function renderDice() {
  const total = state.dice[0] + state.dice[1];
  byId("dice").setAttribute("aria-label", total ? `Dice: ${state.dice[0]} and ${state.dice[1]}` : "Dice not rolled yet");
  byId("dice").replaceChildren(...state.dice.map((value) => {
    const die = el("div", "die");
    for (const cell of PIPS[value]) {
      const pip = el("i", "pip");
      pip.style.gridArea = `${Math.ceil(cell / 3)} / ${((cell - 1) % 3) + 1}`;
      die.append(pip);
    }
    return die;
  }));
}

function renderTurn() {
  const player = state.players[state.current];
  const square = state.squares[player.position];
  const latest = state.events.filter((event) => event.kind !== "round").slice(-1)[0];
  let message = latest ? latest.text : "";
  const actions = [];

  if (state.phase === "over") {
    const names = state.winners.map((id) => state.players[id].name);
    const best = `a total of ${florins(state.players[state.winners[0]].score)}`;
    message = names.length > 1 ? `${names.join(" and ")} share the win with ${best} each.`
      : names[0] === "You" ? `You win with ${best}.` : `${names[0]} wins with ${best}.`;
    actions.push(button("New game", openMenu, true));
  } else if (isHumanTurn()) {
    if (state.phase === "roll") {
      message = "Your turn.";
      actions.push(button("Roll dice", () => move("/api/roll"), true));
    } else {
      const thing = state.phase === "buy" ? `Buy ${square.name}`
        : square.building === 0 ? `Build a house on ${square.name}` : `Build a hotel on ${square.name}`;
      message = `${thing} for ${florins(state.decisionPrice)}? You have ${player.cash}.`;
      actions.push(button(state.phase === "buy" ? "Buy" : "Build", () => move("/api/decide", { choice: "yes" }), true));
      actions.push(button("No, thanks", () => move("/api/decide", { choice: "no" })));
    }
  }
  byId("message").textContent = message;
  byId("actions").replaceChildren(...actions);
  if (actions.length && !document.querySelector("dialog[open]")) actions[0].focus({ preventScroll: true });
}

function renderPlayers() {
  byId("players").replaceChildren(...state.order.map((id) => {
    const player = state.players[id];
    const item = el("li", `p${id}`);
    if (player.bankrupt) item.classList.add("bankrupt");
    if (id === state.current && state.phase !== "over") item.classList.add("current");
    const count = state.squares.filter((square) => square.owner === id).length;
    item.append(token(id), el("span", "", player.name), el("span", "cash", player.bankrupt ? "" : florins(player.cash)));
    item.append(el("small", "", player.bankrupt ? "Bankrupt"
      : `${count} ${count === 1 ? "property" : "properties"}, total ${player.score}`));
    return item;
  }));
}

function renderLog() {
  const log = byId("log");
  log.replaceChildren(...state.events.map((event) => {
    const kind = event.kind === "round" ? "round-start" : event.kind;
    return el("li", kind, event.text);
  }));
  log.scrollTop = log.scrollHeight;
}

function render() {
  if (state.phase === "none") return;
  byId("round").textContent = `Round ${state.round} of ${state.maxRounds}`;
  byId("pause").disabled = state.phase === "over";
  renderBoard();
  renderDice();
  renderTurn();
  renderPlayers();
  renderCard();
  renderLog();
}

function openMenu() {
  clearTimeout(timer);
  byId("menu-error").textContent = "";
  byId("close-menu").hidden = state.phase === "none";
  byId("current-code").textContent = state.phase === "none" ? "" : ` This game: ${state.code}.`;
  if (!byId("menu").open) byId("menu").showModal();
}

async function load() {
  try {
    state = await request("/api/state");
  } catch (error) {
    showProblem("The game program is not running any more.");
    return;
  }
  render();
  if (state.phase === "none") openMenu();
  else scheduleComputer();
}

byId("new-game").addEventListener("submit", async (event) => {
  event.preventDefault();
  if (busy) return;
  busy = true;
  const data = new FormData(event.target);
  try {
    state = await request("/api/new", Object.fromEntries(data));
    selected = null;
    setPaused(false);
    busy = false;
    byId("menu").close();
    render();
    scheduleComputer();
  } catch (error) {
    byId("menu-error").textContent = error instanceof TypeError ? "The game program is not running any more." : error.message;
  }
  busy = false;
});

byId("new-game").addEventListener("change", (event) => {
  if (event.target.name === "mode") byId("name-field").hidden = event.target.value === "watch";
});

function setPaused(value) {
  paused = value;
  byId("pause").textContent = paused ? "Resume" : "Pause";
}

byId("pause").addEventListener("click", () => { setPaused(!paused); scheduleComputer(); });
byId("speed").addEventListener("change", scheduleComputer);
byId("open-menu").addEventListener("click", openMenu);
byId("close-menu").addEventListener("click", () => byId("menu").close());
byId("open-rules").addEventListener("click", () => { clearTimeout(timer); byId("rules").showModal(); });
byId("close-rules").addEventListener("click", () => byId("rules").close());
byId("menu").addEventListener("cancel", (event) => { if (state.phase === "none") event.preventDefault(); });
for (const id of ["menu", "rules"]) byId(id).addEventListener("close", () => { if (state.phase !== "none") scheduleComputer(); });
byId("quit").addEventListener("click", async () => {
  try { await request("/api/quit", {}); } catch (error) { /* already stopped */ }
  document.body.replaceChildren(el("p", "goodbye", "Florin Trust has stopped. You can close this tab."));
});

load();
