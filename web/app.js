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
let lastPerson = null;  // the person whose buttons were shown last
let changes = [];  // how much money each player gained or lost in the last move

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
const severalPeople = () => state.players.filter((player) => player.human).length > 1;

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
    const before = state.players.map((player) => player.cash);
    const { phase } = state;
    state = await request(path, { version: state.version, ...params });
    changes = state.players.map((player, id) => player.cash - before[id]);
    // A new decision shows its own square, not the one selected before.
    if (state.phase !== phase && ["buy", "build", "bid", "trade"].includes(state.phase)) selected = null;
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
  const talking = news.length || state.phase === "trade";
  const delay = talking ? speed * 3 : state.phase === "bid" ? speed / 2 : speed;
  timer = setTimeout(() => move("/api/cpu"), delay);
}

// The squares the game is about right now: an auction, an offer or a debt.
function topic() {
  const spots = new Map();
  if (state.phase === "bid") spots.set(state.auction.square, "Auction");
  if (state.phase === "buy" || state.phase === "build") spots.set(state.players[state.current].position, "");
  if (state.phase === "trade") {
    const { from, to, give, take } = state.trade;
    const mine = state.players[to].human ? "You get" : state.players[from].human ? "You give" : `To ${state.players[to].name}`;
    const theirs = state.players[to].human ? "You give" : state.players[from].human ? "You get" : `To ${state.players[from].name}`;
    give.forEach((index) => spots.set(index, mine));
    take.forEach((index) => spots.set(index, theirs));
  }
  if (state.phase === "pay" && isHumanTurn()) {
    [...state.mortgageable, ...state.sellable].forEach((index) => spots.set(index, ""));
  }
  return spots;
}

// Rings these squares and fades the others. Without squares, the board is normal.
function spotlight(spots) {
  const board = byId("board");
  board.classList.toggle("spotlight", spots.size > 0);
  board.querySelectorAll(".square").forEach((node, index) => {
    node.classList.toggle("spot", spots.has(index));
    node.classList.toggle("spot-give", spots.get(index) === "You give");
    node.querySelector(".tag")?.remove();
    if (spots.get(index)) node.append(el("span", "tag", spots.get(index)));
  });
}

const pointAt = (indexes) => spotlight(new Map(indexes.map((index) => [index, ""])));

// Shows squares while a node is pointed at.
function pointsAt(node, indexes) {
  if (!indexes.length) return;
  node.addEventListener("mouseenter", () => pointAt(indexes));
  node.addEventListener("mouseleave", () => spotlight(topic()));
}

const isAny = (index, ...lists) => isHumanTurn() && lists.some((list) => list.includes(index));

function rentText(square) {
  if (square.mortgaged) return "no rent";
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

    if (isAny(index, state.buildable)) node.classList.add("can-build");
    if (square.mortgaged) node.classList.add("mortgaged");
    if (square.property) {
      const strip = el("span", "strip");
      strip.append(...buildings(square));
      node.append(strip);
    }
    const label = el("span", "label");
    label.append(el("b", "", square.property || large ? square.name : TYPE_NAMES[square.type]));
    const pot = square.type === "rest" && state.pot !== null ? `pot ${state.pot}` : "";
    const detail = pot || (square.owner !== null ? rentText(square) : square.price > 0 ? square.price : large ? "" : square.name);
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
    node.setAttribute("aria-label", `${square.name}, ${TYPE_NAMES[square.type]}${pot && `, ${pot} florins`}${owner}${here}`);
    node.addEventListener("click", () => {
      selected = selected === index ? null : index;
      renderCard();
    });
    board.append(node);
  });
  spotlight(topic());
}

// One letter for each person, or two if they start with the same one.
function personLabels() {
  const names = state.players.filter((player) => player.human).map((player) => [...player.name]);
  const styles = [() => "", (name) => name.slice(1).pop() || "", (name) => name[1] || ""];
  const labels = styles.map((second) => names.map((name) => name[0].toUpperCase() + second(name)));
  return labels.find((all) => new Set(all).size === all.length) || labels[1];
}

function token(id) {
  const player = state.players[id];
  // People come before the computers.
  return el("span", `token p${id}`, player.human ? personLabels()[id] : player.name.slice(-1));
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
  const about = state.phase === "bid" ? state.auction.square : state.players[state.current].position;
  const index = selected !== null ? selected : deciding ? about : null;
  card.hidden = index === null || !state.squares[index].property;
  if (card.hidden) return;
  const square = state.squares[index];
  const rows = [["Price", square.price]];
  if (square.buildPrice > 0) rows.push(["One building", square.buildPrice]);
  square.rents.forEach((rent, level) => rows.push([rentName(square, level), rent]));
  rows.push(["Owner", square.owner === null ? "Free" : state.players[square.owner].name]);
  if (square.mortgaged) rows.push(["Mortgaged, pay off for", square.redemption]);
  const viewer = isHumanTurn() ? state.actor : severalPeople() ? -1 : state.players.findIndex((player) => player.human);
  if (square.group >= 0 && viewer >= 0) {
    const whose = severalPeople() ? state.players[viewer].name : "You";
    rows.push([`${whose} in this group`, groupText(square.group, viewer)]);
  }
  const list = el("dl");
  for (const [name, value] of rows) list.append(el("dt", "", name), el("dd", "", value));
  card.replaceChildren(el("h3", "", `${square.name}, ${TYPE_NAMES[square.type]}`), list);
  const actions = el("div", "card-actions");
  const offer = (allowed, text, path, primary) => {
    if (isAny(index, allowed)) actions.append(button(text, () => move(path, { square: index }), primary));
  };
  offer(state.buildable, `Build a ${square.level === square.rents.length - 2 ? "hotel" : "house"} for ${square.buildPrice}`, "/api/build", true);
  offer(state.sellable, `Sell a building for ${square.sale}`, "/api/sell");
  offer(state.mortgageable, `Mortgage for ${square.mortgage}`, "/api/mortgage");
  offer(state.redeemable, `Pay off mortgage for ${square.redemption}`, "/api/redeem", true);
  if (actions.children.length) card.append(actions);
}

// "2 of 3": how many squares of a group a player has, perhaps after a trade.
function groupText(group, player, gained = [], lost = []) {
  let size = 0;
  let owned = 0;
  state.squares.forEach((square, index) => {
    if (square.group !== group) return;
    size += 1;
    if ((square.owner === player && !lost.includes(index)) || gained.includes(index)) owned += 1;
  });
  return `${owned} of ${size}`;
}

// What an offer means for the person who must answer it.
function offerSummary() {
  const { to, give, take, cash, giveCards, takeCards } = state.trade;
  const side = (title, indexes, cards, money, gets) => {
    const box = el("div");
    box.append(el("h3", "", title));
    for (const index of indexes) {
      const square = state.squares[index];
      const line = el("p", "offer-line");
      const after = gets ? groupText(square.group, to, give, take) : groupText(square.group, to);
      line.append(el("i", `swatch g${square.group}`), el("b", "", square.name),
        el("small", "", `${square.price}${square.mortgaged ? ", mortgaged" : ""}. ${gets ? "Then you have" : "Now you have"} ${after}`));
      box.append(line);
    }
    if (cards) box.append(el("p", "", cards === 1 ? "1 prison card" : `${cards} prison cards`));
    if (money > 0) box.append(el("p", "", florins(money)));
    if (!indexes.length && !cards && money <= 0) box.append(el("p", "", "Nothing"));
    return box;
  };
  const summary = el("div", "offer");
  summary.append(side("You get", give, giveCards, cash, true), side("You give", take, takeCards, -cash, false));
  return summary;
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
    actions.push(button("New game", openMenu, true), button("Statistics", openStats));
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
      message = `${player.name} offers you a trade.`;
      actions.push(offerSummary());
      actions.push(button("Accept", () => move("/api/answer", { choice: "yes" }), true));
      actions.push(button("Refuse", () => move("/api/answer", { choice: "no" })));
    } else if (state.phase === "pay") {
      const to = state.debt.creditor < 0 ? "the bank" : state.players[state.debt.creditor].name;
      message = `You owe ${florins(state.debt.amount)} to ${to} and have ${me.cash}. Select a marked square to sell or mortgage.`;
      actions.push(button("Choose for me", () => move("/api/raise")));
    } else {
      const thing = state.phase === "buy" ? `Buy ${square.name}`
        : square.level === 0 ? `Build a house on ${square.name}` : `Build a hotel on ${square.name}`;
      message = `${thing} for ${florins(state.decisionPrice)}? You have ${player.cash}.`;
      actions.push(button(state.phase === "buy" ? "Buy" : "Build", () => move("/api/decide", { choice: "yes" }), true));
      actions.push(button("No, thanks", () => move("/api/decide", { choice: "no" })));
    }
  }
  const asked = state.phase !== "over" && isHumanTurn();
  if (asked && severalPeople()) message = `${me.name}: ${message}`;
  byId("message").textContent = [...news.filter((text) => text !== message), message].join(" ");
  byId("actions").replaceChildren(...actions);
  const first = byId("actions").querySelector("button, input");
  // Nothing preselected for a trade, a debt or the next person: Enter must not
  // decide it by accident.
  const samePerson = !asked || !severalPeople() || lastPerson === state.actor;
  if (asked) lastPerson = state.actor;
  if (first && samePerson && !["trade", "pay"].includes(state.phase) && !document.querySelector("dialog[open]")) first.focus({ preventScroll: true });
}

function bidForm(minimum, cash) {
  const form = el("form", "bid");
  const small = state.mode === "quick" ? 1 : 10;
  const amount = el("input");
  Object.assign(amount, { type: "number", min: minimum, max: cash, step: 1, value: minimum, required: true });
  amount.setAttribute("aria-label", "Your bid in florins");
  const submit = el("button", "primary", "Bid");
  const more = (step) => button(`+${step}`, () => {
    amount.value = Math.min(cash, Math.max(minimum, Number(amount.value) || 0) + step);
  });
  form.append(amount, more(small), more(5 * small), submit, button("Pass", () => move("/api/pass")));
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
    label.append(box, el("i", `swatch g${square.group}`), el("span", "", square.name),
      el("small", "", `${square.mortgaged ? "mortgaged, " : ""}${square.price}, has ${groupText(square.group, owner)}`));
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
  for (const [side, id] of [["give", state.actor], ["take", to]]) {
    byId(`${side}-cards`).value = 0;
    byId(`${side}-cards`).max = state.players[id].prisonCards;
    byId(`${side}-cards-field`).hidden = state.players[id].prisonCards === 0;
  }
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
    giveCards: byId("give-cards").value, takeCards: byId("take-cards").value,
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
    const owned = state.squares.flatMap((square, index) => (square.owner === id ? [index] : []));
    const count = owned.length;
    const cash = el("span", "cash", player.bankrupt ? "" : florins(player.cash));
    const change = changes[id];
    if (change && !player.bankrupt) cash.prepend(el("small", change > 0 ? "gain" : "loss", `${change > 0 ? "+" : "\u2212"}${Math.abs(change)}`), " ");
    item.append(token(id), el("span", "", player.name), cash);
    pointsAt(item, owned);
    const extras = (player.prisonTurn ? ", in prison" : "") + (player.prisonCards ? ", prison card" : "");
    item.append(el("small", "", player.bankrupt ? "Bankrupt"
      : `${count} ${count === 1 ? "property" : "properties"}, total ${player.score}${extras}`));
    return item;
  }));
}

function renderLog() {
  const log = byId("log");
  log.replaceChildren(...state.events.map((event) => {
    const line = el("li", `event-${event.kind}`, event.text);
    pointsAt(line, event.squares);
    return line;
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

async function openMenu() {
  clearTimeout(timer);
  byId("menu-error").textContent = "";
  byId("close-menu").hidden = state.phase === "none";
  byId("current-code").textContent = state.phase === "none" ? "" : ` This game: ${state.code}.`;
  byId("continue").hidden = true;
  if (!byId("menu").open) byId("menu").showModal();
  if (state.phase !== "none") return;
  const last = (await request("/api/saves").catch(() => [])).find((save) => save.id === "auto");
  if (!last || state.phase !== "none") return;
  byId("continue").hidden = false;
  byId("continue-game").textContent = `Continue your last game (${saveTitle(last)})`;
}

const saveTitle = (save) => `${save.board === "quick" ? "Quick" : "Standard"}, round ${save.round} of ${save.rounds}`;

function showGame(next) {
  state = next;
  selected = null;
  changes = [];
  lastPerson = null;
  seen = state.events.length ? state.events[state.events.length - 1].id : -1;
  setPaused(false);
  for (const id of ["menu", "saves"]) if (byId(id).open) byId(id).close();
  render();
  scheduleComputer();
}

// A computer's move may still be on its way when a game is started or loaded.
async function moveFinished() {
  while (busy) await new Promise((resolve) => { setTimeout(resolve, 20); });
}

async function loadGame(id, errorId) {
  await moveFinished();
  try {
    showGame(await request("/api/load", { id }));
  } catch (error) {
    byId(errorId).textContent = error instanceof TypeError ? "The game program is not running any more." : error.message;
  }
}

function renderSaves(saves) {
  byId("saves-error").textContent = "";
  byId("save-game").disabled = state.phase === "none" || state.phase === "over";
  byId("save-list").replaceChildren(...(saves.length ? saves : [null]).map((save) => {
    if (!save) return el("li", "hint", "No saved games yet.");
    const item = el("li");
    const about = el("div");
    about.append(el("b", "", `${save.id === "auto" ? "Last game: " : ""}${saveTitle(save)}`),
      el("small", "", `${save.name.trim() || "You"}, ${save.players} players, ${save.level}. ${new Date(save.savedAt * 1000).toLocaleString()}`));
    const remove = button("Delete", () => {
      // The second click deletes, because it cannot be undone.
      if (remove.textContent === "Delete") remove.textContent = "Really delete?";
      else changeSaves("/api/delete-save", { id: save.id });
    });
    item.append(about, button("Load", () => loadGame(save.id, "saves-error")), remove);
    return item;
  }));
}

async function changeSaves(path, params) {
  try {
    renderSaves(await request(path, params));
  } catch (error) {
    byId("saves-error").textContent = error instanceof TypeError ? "The game program is not running any more." : error.message;
  }
}

function openSaves() {
  clearTimeout(timer);
  byId("saves").showModal();
  changeSaves("/api/saves");
}

byId("continue-game").addEventListener("click", () => loadGame("auto", "menu-error"));
byId("open-saves").addEventListener("click", openSaves);
byId("menu-saves").addEventListener("click", openSaves);
byId("close-saves").addEventListener("click", () => byId("saves").close());
byId("save-game").addEventListener("click", () => changeSaves("/api/save", {}));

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
  await moveFinished();
  busy = true;
  const data = new FormData(event.target);
  try {
    const next = await request("/api/new", data);
    busy = false;
    showGame(next);
  } catch (error) {
    byId("menu-error").textContent = error instanceof TypeError ? "The game program is not running any more." : error.message;
  }
  busy = false;
});

byId("new-game").addEventListener("change", (event) => {
  const people = byId("people");
  const players = byId("player-count");
  if (event.target === people && Number(players.value) < Number(people.value)) players.value = Math.max(2, people.value);
  if (event.target === players && Number(players.value) < Number(people.value)) people.value = players.value;
  renderNames();
  if (event.target.name === "board") {
    const quick = event.target.value === "quick";
    byId("cash").value = quick ? 100 : 1500;
    byId("auctions").value = quick ? "off" : "on";
    byId("doubleStart").value = byId("pot").value = "off";
    byId("trading").value = "on";
    showBoardRules();
  }
  // Standard games need more time to end by themselves.
  if (event.target.name === "board" && ["50", "100"].includes(byId("rounds").value)) {
    byId("rounds").value = event.target.value === "quick" ? 50 : 100;
  }
});

// Quick has no taxes, Piazza or groups. Disabled choices are not sent.
function showBoardRules() {
  const quick = new FormData(byId("new-game")).get("board") === "quick";
  document.querySelectorAll(".standard-only").forEach((field) => {
    field.hidden = quick;
    if (field.lastElementChild) field.lastElementChild.disabled = quick;
  });
}
showBoardRules();

// The browser can only point at a wrong amount while it is visible.
byId("cash").addEventListener("invalid", () => { byId("house-rules").open = true; });

// One field for each person. What was typed stays.
function renderNames() {
  const playing = new FormData(byId("new-game")).get("mode") === "play";
  const count = playing ? Number(byId("people").value) : 0;
  byId("people-field").hidden = !playing;
  const names = byId("names");
  while (names.children.length > count) names.lastChild.remove();
  while (names.children.length < count) {
    const field = el("label", "field");
    const input = el("input");
    Object.assign(input, { name: `name${names.children.length + 1}`, type: "text", maxLength: 16, autocomplete: "off" });
    field.append(el("span"), input);
    names.append(field);
  }
  [...names.children].forEach((field, index) => {
    field.firstChild.textContent = count === 1 ? "Your name" : `Name of player ${index + 1}`;
    field.lastChild.placeholder = count === 1 ? "You" : `Player ${index + 1}`;
  });
}
renderNames();

const SVG = "http://www.w3.org/2000/svg";
function svg(tag, attributes, text) {
  const node = document.createElementNS(SVG, tag);
  for (const [name, value] of Object.entries(attributes)) node.setAttribute(name, value);
  if (text !== undefined) node.textContent = text;
  return node;
}

// A round number that divides the height of the chart into two to five parts.
function niceStep(highest) {
  const power = 10 ** Math.floor(Math.log10(highest / 2));
  return [1, 2, 2.5, 5, 10].map((factor) => factor * power).find((step) => highest / step <= 5);
}

// Everybody's total, round by round. A bankrupt player's line ends at zero.
function totalsChart(totals, width) {
  const height = 300;
  const box = { left: 52, right: width - 16, top: 12, bottom: height - 40 };
  const rounds = totals.length - 1;
  const highest = Math.max(...totals.flat(), 1);
  const x = (round) => box.left + (box.right - box.left) * round / rounds;
  const y = (total) => box.bottom - (box.bottom - box.top) * total / highest;
  const chart = svg("svg", { viewBox: `0 0 ${width} ${height}`, role: "img", tabindex: 0,
    "aria-label": "Total of each player after every round. The table below has the same numbers." });
  const step = niceStep(highest);
  for (let total = 0; total <= highest; total += step) {
    chart.append(svg("line", { class: "grid", x1: box.left, x2: box.right, y1: y(total), y2: y(total) }));
    chart.append(svg("text", { x: box.left - 8, y: y(total) + 4, "text-anchor": "end" }, total.toLocaleString()));
  }
  const every = Math.max(1, Math.ceil(rounds / (width < 500 ? 5 : 10)));
  for (let round = 0; round <= rounds; round += every) {
    chart.append(svg("text", { x: x(round), y: box.bottom + 18, "text-anchor": "middle" }, round));
  }
  chart.append(svg("text", { x: (box.left + box.right) / 2, y: height - 4, "text-anchor": "middle" }, "Rounds played"));
  const cross = svg("line", { class: "cross", y1: box.top, y2: box.bottom, visibility: "hidden" });
  chart.append(cross);
  for (const id of state.order) {
    const zero = totals.findIndex((row) => row[id] === 0);
    const last = state.players[id].bankrupt && zero >= 0 ? zero : rounds;
    const points = totals.slice(0, last + 1).map((row, round) => `${x(round).toFixed(1)},${y(row[id]).toFixed(1)}`);
    chart.append(svg("polyline", { class: `line p${id}`, points: points.join(" ") }));
    chart.append(svg("circle", { class: `end p${id}`, cx: x(last), cy: y(totals[last][id]), r: 5 }));
  }

  const frame = el("div", "chart");
  const tooltip = el("div", "tooltip");
  tooltip.hidden = true;
  frame.append(chart, tooltip);
  let shown = rounds;
  const show = (round) => {
    shown = Math.min(rounds, Math.max(0, round));
    cross.setAttribute("x1", x(shown));
    cross.setAttribute("x2", x(shown));
    cross.setAttribute("visibility", "visible");
    const ranking = [...state.order].sort((a, b) => totals[shown][b] - totals[shown][a]);
    tooltip.replaceChildren(el("b", "", shown === 0 ? "Start" : `After round ${shown}`), ...ranking.map((id) => {
      const line = el("div", `p${id}`);
      line.append(el("i"), el("b", "", totals[shown][id].toLocaleString()), el("span", "", state.players[id].name));
      return line;
    }));
    tooltip.hidden = false;
    const left = x(shown) / width * frame.clientWidth;
    const fitsRight = left + 12 + tooltip.offsetWidth < frame.clientWidth;
    tooltip.style.left = `${Math.max(0, fitsRight ? left + 12 : left - 12 - tooltip.offsetWidth)}px`;
  };
  const hide = () => {
    tooltip.hidden = true;
    cross.setAttribute("visibility", "hidden");
  };
  chart.addEventListener("pointermove", (event) => {
    const area = chart.getBoundingClientRect();
    const at = (event.clientX - area.left) / area.width * width;
    show(Math.round((at - box.left) / (box.right - box.left) * rounds));
  });
  chart.addEventListener("pointerleave", hide);
  chart.addEventListener("focus", () => show(shown));
  chart.addEventListener("blur", hide);
  chart.addEventListener("keydown", (event) => {
    const change = { ArrowLeft: -1, ArrowRight: 1 }[event.key];
    if (!change) return;
    event.preventDefault();
    show(shown + change);
  });
  return frame;
}

function table(headings, rows) {
  const node = el("table");
  const head = el("tr");
  head.append(...headings.map((text) => el("th", "", text)));
  const lines = rows.map((row) => {
    const line = el("tr");
    line.append(...row.map((value) => el("td", "", value)));
    return line;
  });
  node.append(el("thead"), el("tbody"));
  node.firstChild.append(head);
  node.lastChild.append(...lines);
  const frame = el("div", "scroll");
  frame.append(node);
  return frame;
}

function openStats() {
  const { players, totals, mostVisited, visits, bestEarner, earned, highestRent } = state.statistics;
  const standard = state.mode === "standard";
  byId("stats").showModal();  // first, so that the chart knows its width
  const legend = el("div", "legend");
  legend.append(...state.order.map((id) => {
    const item = el("span");
    item.append(token(id), state.players[id].name);
    return item;
  }));
  const facts = el("ul", "facts");
  if (highestRent.amount > 0) {
    facts.append(el("li", "", `Highest rent: ${florins(highestRent.amount)}, from ${state.players[highestRent.player].name} to ${state.players[highestRent.other].name} on ${state.squares[highestRent.square].name}.`));
    facts.append(el("li", "", `Best earner: ${state.squares[bestEarner].name}, with ${florins(earned)} of rent.`));
  }
  if (mostVisited >= 0) facts.append(el("li", "", `Most visited: ${state.squares[mostVisited].name}, ${visits} times.`));
  const ranking = [...state.order].sort((a, b) => state.players[b].score - state.players[a].score || players[b].bankruptIn - players[a].bankruptIn);
  const extra = standard ? ["Trades", "Prison"] : [];
  const overview = table(["Player", "Total", "Rent received", "Rent paid", "Bought", "Built", ...extra], ranking.map((id) => {
    const own = players[id];
    const total = own.bankruptIn ? `Bankrupt in round ${own.bankruptIn}` : state.players[id].score.toLocaleString();
    return [state.players[id].name, total, own.rentReceived.toLocaleString(), own.rentPaid.toLocaleString(), own.properties, own.buildings,
      ...(standard ? [own.trades, own.arrests] : [])];
  }));
  const details = el("details");
  details.append(el("summary", "", "Totals of every round"), table(["Rounds played", ...state.order.map((id) => state.players[id].name)],
    totals.map((row, round) => [round, ...state.order.map((id) => row[id].toLocaleString())])));
  byId("stats-body").replaceChildren(overview, facts, el("h3", "", "Total: cash, properties and buildings, in florins"),
    legend, totalsChart(totals, byId("stats-body").clientWidth), details);
}
byId("close-stats").addEventListener("click", () => byId("stats").close());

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
  const now = byId("house-rules-now");
  now.hidden = state.phase === "none";
  const rules = [["auctions", state.auctions], ["double pay for landing on the start", state.doubleStart]];
  if (state.mode === "standard") rules.push(["trading", state.trading], ["the pot on the Piazza", state.pot !== null]);
  const names = (on) => rules.filter((rule) => rule[1] === on).map((rule) => rule[0]).join(", ") || "nothing";
  now.textContent = `This game: ${florins(state.startingCash)} to start. On: ${names(true)}. Off: ${names(false)}.`;
  byId("rules").showModal();
});
byId("close-rules").addEventListener("click", () => byId("rules").close());
byId("menu").addEventListener("cancel", (event) => { if (state.phase === "none") event.preventDefault(); });
for (const id of ["menu", "rules", "trade", "saves"]) byId(id).addEventListener("close", () => { if (state.phase !== "none") scheduleComputer(); });
byId("quit").addEventListener("click", async () => {
  try { await request("/api/quit", {}); } catch (error) { /* already stopped */ }
  clearTimeout(timer);
  state = { phase: "none" };
  document.body.replaceChildren(el("p", "goodbye", "Florin Trust has stopped. You can close this tab."));
  window.close();  // some browsers do not allow it, and then the message stays
});

load();
