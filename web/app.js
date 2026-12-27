"use strict";

const byId = (id) => document.getElementById(id);
const PIPS = { 0: [], 1: [5], 2: [1, 9], 3: [1, 5, 9], 4: [1, 3, 7, 9], 5: [1, 3, 5, 7, 9], 6: [1, 3, 4, 6, 7, 9] };
const TYPE_NAMES = { start: "Start", rest: "Rest", economy: "Economy", standard: "Standard", luxury: "Luxury", street: "Street", gate: "Gate", utility: "Utility", tax: "Tax", fortune: "Card", council: "Card", prison: "Prison", arrest: "Go to prison" };

let state = { phase: "none" };
let paused = false;
let busy = false;
let selected = null;
let timer = 0;
let seen = -1;  // id of the last event already shown
let news = [];  // cards and trade answers since the last move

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
// The player who must act: in auctions and trades it can be someone else's turn.
const isHumanTurn = () => state.players[state.actor].human;

// Square 0 is the bottom right corner; play runs left, up, right and down.
function gridPosition(index) {
  const length = state.squares.length / 4;
  const last = length + 1;
  const step = index % length;
  return [[last, last - step], [last - step, 1], [1, 1 + step], [1 + step, last]][Math.floor(index / length)];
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

async function move(path, params = {}, onProblem = showProblem) {
  if (busy) return;
  busy = true;
  clearTimeout(timer);
  for (const node of byId("actions").querySelectorAll("button, input")) node.disabled = true;
  let problem = "";
  try {
    state = await request(path, { version: state.version, ...params });
  } catch (error) {
    problem = error instanceof TypeError ? "The game program is not running any more." : error.message;
  }
  busy = false;
  if (problem) {
    onProblem(problem);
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
  const waiting = state.phase !== "over" && !isHumanTurn();
  if (!waiting || paused || busy || document.querySelector("dialog[open]")) return;
  const speed = Number(byId("speed").value);
  const delay = news.length ? speed * 3 : state.phase === "bid" ? speed / 2 : speed;
  timer = setTimeout(() => move("/api/cpu"), delay);
}

function rentText(square) {
  return square.type === "utility" ? `${square.rent} x dice` : `rent ${square.rent}`;
}

function buildings(square) {
  if (square.hotel) return [el("i", "hotel")];
  return Array.from({ length: square.level }, () => el("i", "house"));
}

function renderBoard() {
  const board = byId("board");
  const large = state.mode === "standard";
  board.classList.toggle("large", large);
  board.querySelectorAll(".square").forEach((node) => node.remove());
  const focus = state.players[state.current].position;
  state.squares.forEach((square, index) => {
    const node = el("button", `square ${square.type}`);
    if (square.property) node.classList.add("property");
    else if (square.type !== "start" && square.type !== "tax") node.classList.add("rest");
    if (square.group >= 0) node.classList.add(`g${square.group}`);
    node.type = "button";
    const [row, column] = gridPosition(index);
    node.style.gridArea = `${row} / ${column}`;
    if (square.owner !== null) node.classList.add("owned", `p${square.owner}`);
    if (index === focus && state.phase !== "over") node.classList.add("here");

    if (isHumanTurn() && state.buildable.includes(index)) node.classList.add("can-build");
    if (square.property) {
      const strip = el("span", "strip");
      strip.append(...buildings(square));
      node.append(strip);
    }
    const label = el("span", "label");
    label.append(el("b", "", square.property || large ? square.name : TYPE_NAMES[square.type]));
    const detail = square.owner !== null ? rentText(square) : square.price > 0 ? square.price : large ? "" : square.name;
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

function rentName(square, level) {
  if (square.type === "gate") return `Rent with ${level + 1} ${level === 0 ? "gate" : "gates"}`;
  if (square.type === "utility") return level === 0 ? "Dice times, one owned" : "Dice times, both owned";
  if (level === 0) return "Rent, empty";
  if (level === square.rents.length - 1) return "Rent, hotel";
  return square.rents.length === 3 ? "Rent, house" : `Rent, ${level} ${level === 1 ? "house" : "houses"}`;
}

function renderCard() {
  const card = byId("card");
  const deciding = ["buy", "build", "bid"].includes(state.phase);
  const index = selected !== null ? selected : deciding ? state.players[state.current].position : null;
  card.hidden = index === null || !state.squares[index].property;
  if (card.hidden) return;
  const square = state.squares[index];
  const rows = [["Price", square.price]];
  if (square.buildPrice > 0) rows.push(["One building", square.buildPrice]);
  square.rents.forEach((rent, level) => rows.push([rentName(square, level), rent]));
  rows.push(["Owner", square.owner === null ? "Free" : state.players[square.owner].name]);
  const list = el("dl");
  for (const [name, value] of rows) list.append(el("dt", "", name), el("dd", "", value));
  card.replaceChildren(el("h3", "", `${square.name}, ${TYPE_NAMES[square.type]}`), list);
  if (isHumanTurn() && state.buildable.includes(index)) {
    const kind = square.level === square.rents.length - 2 ? "hotel" : "house";
    card.append(button(`Build a ${kind} for ${square.buildPrice}`, () => move("/api/build", { square: index }), true));
  }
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
  const me = state.players[state.actor];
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
      if (player.prisonTurn) {
        message = `You are in prison. Roll a double to leave: try ${player.prisonTurn} of 3.`;
      } else {
        message = state.buildable.length ? "Your turn. You can build on the marked squares first." : "Your turn.";
      }
      actions.push(button("Roll dice", () => move("/api/roll"), true));
      if (player.prisonTurn && player.prisonCards) actions.push(button("Use card", () => move("/api/prison", { how: "card" })));
      if (player.prisonTurn && player.cash >= 50) actions.push(button("Pay 50", () => move("/api/prison", { how: "fine" })));
      if (state.canTrade) actions.push(button("Trade", openTrade));
    } else if (state.phase === "bid") {
      const { square: index, bid, leader, minimum } = state.auction;
      message = `Auction: ${state.squares[index].name}. `
        + (leader < 0 ? "No bids yet." : `${state.players[leader].name} bid ${florins(bid)}.`) + ` You have ${me.cash}.`;
      actions.push(bidForm(minimum, me.cash));
    } else if (state.phase === "trade") {
      message = latest.text;
      actions.push(button("Accept", () => move("/api/answer", { choice: "yes" }), true));
      actions.push(button("Refuse", () => move("/api/answer", { choice: "no" })));
    } else {
      const thing = state.phase === "buy" ? `Buy ${square.name}`
        : square.level === 0 ? `Build a house on ${square.name}` : `Build a hotel on ${square.name}`;
      message = `${thing} for ${florins(state.decisionPrice)}? You have ${player.cash}.`;
      actions.push(button(state.phase === "buy" ? "Buy" : "Build", () => move("/api/decide", { choice: "yes" }), true));
      actions.push(button("No, thanks", () => move("/api/decide", { choice: "no" })));
    }
  }
  byId("message").textContent = [...news.filter((text) => text !== message), message].join(" ");
  byId("actions").replaceChildren(...actions);
  const first = byId("actions").querySelector("button, input");
  // No preselected answer to a trade: Enter must not accept it by accident.
  if (first && state.phase !== "trade" && !document.querySelector("dialog[open]")) first.focus({ preventScroll: true });
}

function bidForm(minimum, cash) {
  const form = el("form", "bid");
  const amount = el("input");
  Object.assign(amount, { type: "number", min: minimum, max: cash, step: 1, value: minimum, required: true });
  amount.setAttribute("aria-label", "Your bid in florins");
  const submit = el("button", "primary", "Bid");
  form.append(amount, submit, button("Pass", () => move("/api/pass")));
  form.addEventListener("submit", (event) => {
    event.preventDefault();
    move("/api/bid", { amount: amount.value });
  });
  return form;
}

function goods(id, owner) {
  const items = state.squares.flatMap((square, index) => {
    if (square.owner !== owner || !square.tradable) return [];
    const label = el("label");
    const box = el("input");
    Object.assign(box, { type: "checkbox", value: index });
    label.append(box, el("i", `swatch g${square.group}`), el("span", "", square.name), el("small", "", square.price));
    return [label];
  });
  byId(id).replaceChildren(...(items.length ? items : [el("p", "hint", "No properties to trade.")]));
}

function fillTrade() {
  const to = Number(byId("trade-to").value);
  goods("give", state.actor);
  goods("take", to);
  byId("give-cash").max = state.players[state.actor].cash;
  byId("take-cash").max = state.players[to].cash;
  byId("give-cash").value = byId("take-cash").value = 0;
  byId("trade-error").textContent = "";
}

function openTrade() {
  byId("trade-to").replaceChildren(...state.order.filter((id) => id !== state.actor && !state.players[id].bankrupt).map((id) => {
    const option = el("option", "", `${state.players[id].name} (${florins(state.players[id].cash)})`);
    option.value = id;
    return option;
  }));
  fillTrade();
  byId("trade").showModal();
}

byId("trade-to").addEventListener("change", fillTrade);
byId("close-trade").addEventListener("click", () => byId("trade").close());
byId("trade-form").addEventListener("submit", async (event) => {
  event.preventDefault();
  const chosen = (id) => [...byId(id).querySelectorAll(":checked")].map((box) => box.value).join(",");
  let problem = "";
  await move("/api/trade", {
    to: byId("trade-to").value, give: chosen("give"), take: chosen("take"),
    cash: Number(byId("give-cash").value) - Number(byId("take-cash").value),
  }, (text) => { problem = text; });
  byId("trade-error").textContent = problem;
  if (!problem) byId("trade").close();
});

function renderPlayers() {
  byId("players").replaceChildren(...state.order.map((id) => {
    const player = state.players[id];
    const item = el("li", `p${id}`);
    if (player.bankrupt) item.classList.add("bankrupt");
    if (id === state.current && state.phase !== "over") item.classList.add("current");
    const count = state.squares.filter((square) => square.owner === id).length;
    item.append(token(id), el("span", "", player.name), el("span", "cash", player.bankrupt ? "" : florins(player.cash)));
    const extras = (player.prisonTurn ? ", in prison" : "") + (player.prisonCards ? ", prison card" : "");
    item.append(el("small", "", player.bankrupt ? "Bankrupt"
      : `${count} ${count === 1 ? "property" : "properties"}, total ${player.score}${extras}`));
    return item;
  }));
}

function renderLog() {
  const log = byId("log");
  log.replaceChildren(...state.events.map((event) => {
    return el("li", `event-${event.kind}`, event.text);
  }));
  log.scrollTop = log.scrollHeight;
}

function render() {
  if (state.phase === "none") return;
  const isNew = (event) => event.id > seen && ["card", "trade"].includes(event.kind);
  news = state.events.filter(isNew).map((event) => event.text);
  seen = state.events.length ? state.events[state.events.length - 1].id : -1;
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
    seen = -1;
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
byId("open-rules").addEventListener("click", () => {
  clearTimeout(timer);
  const mode = state.mode || new FormData(byId("new-game")).get("board");
  for (const name of ["quick", "standard"]) byId(`rules-${name}`).open = name === mode;
  byId("rules").showModal();
});
byId("close-rules").addEventListener("click", () => byId("rules").close());
byId("menu").addEventListener("cancel", (event) => { if (state.phase === "none") event.preventDefault(); });
for (const id of ["menu", "rules", "trade"]) byId(id).addEventListener("close", () => { if (state.phase !== "none") scheduleComputer(); });
byId("quit").addEventListener("click", async () => {
  try { await request("/api/quit", {}); } catch (error) { /* already stopped */ }
  document.body.replaceChildren(el("p", "goodbye", "Florin Trust has stopped. You can close this tab."));
});

load();
