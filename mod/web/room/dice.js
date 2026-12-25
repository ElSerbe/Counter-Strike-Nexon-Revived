// The room's dice and events (Extra Settings): the two cards' lists of what can come up. The order is the one of the tables of
// botassist's dice.inl: each one's place is its bit in diceBan and eventBan.
(function () {
  "use strict";

  const DICE = [
    ["Speed", "You run much faster"],
    ["Moon boots", "You jump very high"],
    ["Extra health", "Twice the health"],
    ["Regeneration", "Your wounds close by themselves"],
    ["Shield", "Nobody can hurt you"],
    ["Double damage", "Your weapons hurt twice as much"],
    ["Vampire", "Half of the damage you do heals you"],
    ["Ghost", "You are almost invisible"],
    ["Endless ammo", "You never have to reload"],
    ["A gift", "A weapon chosen at random"],
    ["Heavy legs", "You can only walk"],
    ["Frozen", "You can't move"],
    ["On fire", "You're burning! It won't kill you"],
    ["Time bomb", "You blow up in 10 seconds. Run to your enemies!"],
    ["Half health", "Half of your health is gone"],
    ["Dizzy", "Your head goes round and round"],
    ["Shaky hands", "Your aim jumps about"],
    ["Slaps", "An invisible hand keeps hitting you"],
    ["Lit up", "You glow, and everybody sees you"],
    ["Heavy", "You can barely jump"],
    ["Empty guns", "Your magazines are empty"],
    ["Somebody else's place", "You change places with another player"]
  ];
  const EVENTS = [
    ["Low gravity", "Everybody jumps very high"],
    ["Rush", "Everybody runs faster"],
    ["Double damage", "Every weapon hurts twice as much"],
    ["Vampires", "Half of the damage you do heals you"],
    ["Endless ammo", "Nobody has to reload"],
    ["Regeneration", "Everybody's wounds close by themselves"],
    ["Ghosts", "Everybody is almost invisible"],
    ["Earthquake", "The ground shakes"],
    ["Blackout", "The lights are out"],
    ["Meteors", "Look out for the red lights! They don't kill, but they hurt"],
    ["Trampoline", "The floor throws everybody up"],
    ["Musical chairs", "Everybody is in somebody else's place"],
    ["Gifts", "A weapon chosen at random for everybody"]
  ];
  const $ = id => document.getElementById(id);

  // a button for each: the ones that are on can come up
  function chips(box, list, ban, edit, show) {
    box.innerHTML = list.map((t, i) => show(i) ? `<button type="button" class="chip ${i < 10 && list === DICE ? "good" : i < 21 && list === DICE ? "bad" : ""}${ban >> i & 1 ? "" : " on"}" data-i="${i}"${edit ? "" : " disabled"} title="${t[1]}">${t[0]}</button>` : "").join("");
  }

  window.RoomDice = {
    render(room, pick, onOff, edit) {
      const o = room.options, dice = o.dice || 0, events = o.events || 0, luck = o.diceLuck || 0;
      $("dice").value = String(dice);
      $("dice").disabled = !edit;
      pick("diceevery", o.diceEvery || 60, 60, " s");
      pick("dicelasts", o.diceLasts || 20, 20, " s");
      pick("diceluck", luck, 0);
      onOff($("dicebots"), o.diceBots !== false, edit);
      for (const id of ["diceeveryrow", "dicelastsrow", "diceluckrow", "dicebotsrow", "dicebanrow"])
        $(id).classList.toggle("hidden", !dice);
      chips($("diceban"), DICE, o.diceBan || 0, edit, i => luck === 0 || (luck === 1 ? i < 10 : i >= 10 && i < 21));
      pick("events", events, 0, " s");
      pick("eventlasts", o.eventLasts ?? 30, 30, " s");
      $("eventlastsrow").classList.toggle("hidden", !events);
      $("eventbanrow").classList.toggle("hidden", !events);
      chips($("eventban"), EVENTS, o.eventBan || 0, edit, () => true);
    },
    wire(send, options) {
      const number = (id, key) => $(id).addEventListener("change", () => send({ options: { [key]: +$(id).value } }));
      number("dice", "dice");
      number("diceevery", "diceEvery");
      number("dicelasts", "diceLasts");
      number("diceluck", "diceLuck");
      number("events", "events");
      number("eventlasts", "eventLasts");
      const ban = (id, key) => $(id).addEventListener("click", e => {
        const b = e.target.closest("button");
        if (!b || b.disabled) return;
        if (b.classList.contains("on") && $(id).querySelectorAll(".chip.on").length === 1) return; // (one has to stay)
        send({ options: { [key]: ((options()[key] || 0) ^ 1 << +b.dataset.i) >>> 0 } });
      });
      ban("diceban", "diceBan");
      ban("eventban", "eventBan");
    }
  };
})();
