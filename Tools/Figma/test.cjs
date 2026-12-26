// Run with Node, no packages. The checked-in fixture is the plugin's exact wire format.
const assert = require("node:assert/strict");
const exportSelection = require("./code.js");
const fs = require("node:fs");
const path = require("node:path");
const png = "iVBORw0KGgoAAAANSUhEUgAAAAIAAAACCAYAAABytg0kAAAAEUlEQVR4nGP4////fwYYAHEAR8oH+fyBoPYAAAAASUVORK5CYII=";
const blue = { r: 0.1, g: 0.25, b: 0.8 };
const white = { r: 1, g: 1, b: 1 };
const paint = color => ({ type: "SOLID", color });
const rect = (id, name, width, height) => ({ id, name, type: "RECTANGLE", x: 0, y: 0, width, height });
const nav = (destinationId, navigation = "NAVIGATE") => [
  { trigger: { type: "ON_CLICK" }, actions: [{ type: "NODE", navigation, destinationId }] }
];
const main = { ...rect("3:1", "State=Off", 96, 36), type: "COMPONENT", fills: [paint(white)],
  reactions: nav("3:2", "CHANGE_TO") };
const active = { ...rect("3:2", "State=On", 96, 36), type: "COMPONENT", fills: [paint(blue)],
  reactions: nav("3:1", "CHANGE_TO") };
main.parent = { type: "COMPONENT_SET", children: [main, active] };
const instance = { ...rect("1:4", "Mode", 96, 36), type: "INSTANCE", fills: [paint(white)],
  getMainComponentAsync: async () => main };
const card = { ...rect("1:1", "Board", 420, 240), type: "FRAME", layoutMode: "VERTICAL",
  paddingLeft: 12, paddingTop: 12, paddingRight: 12, paddingBottom: 12, itemSpacing: 8,
  counterAxisAlignItems: "CENTER", boundVariables: { itemSpacing: { id: "var:2" } },
  fills: [{ type: "GRADIENT_LINEAR", gradientTransform: [[1, 0, 0], [0, 1, 0]],
    gradientStops: [{ position: 0, color: blue }, { position: 1, color: white }] }],
  effects: [{ type: "DROP_SHADOW", color: { r: 0, g: 0, b: 0, a: 0.25 }, offset: { x: 0, y: 4 }, radius: 12 }],
  children: [
    { ...rect("1:2", "Title", 200, 40), type: "TEXT", fontName: { family: "Inter", style: "Bold" },
      characters: "Choose a mode", fontSize: 18, textAlignHorizontal: "CENTER", layoutSizingHorizontal: "FILL",
      fills: [{ ...paint(white), boundVariables: { color: { id: "var:1" } } }], textStyleId: "s1" },
    { ...rect("1:3", "Icon", 20, 20), type: "VECTOR", exportAsync: async () => Buffer.from(png, "base64") },
    instance,
    { ...rect("1:5", "Continue", 180, 44), cornerRadius: 8, fills: [paint(blue)], reactions: nav("2:1") }
  ]
};
const detail = { ...rect("2:1", "Detail", 420, 240), type: "FRAME", fills: [paint(white)],
  children: [{ ...rect("2:2", "Back", 120, 32), x: 150, y: 190, fills: [paint(blue)],
    constraints: { horizontal: "CENTER", vertical: "MAX" }, reactions: nav("1:1") }] };
const api = {
  currentPage: { selection: [card, detail] }, mixed: Symbol("mixed"), base64Encode: b => b.toString("base64"),
  getStyleByIdAsync: async () => ({ name: "Heading" }),
  variables: { getVariableByIdAsync: async id => ({ id, name: id === "var:1" ? "Ink" : "Gap",
    resolveForConsumer: () => ({ value: id === "var:1" ? white : 8 }) }) }
};
(async () => {
  const result = await exportSelection(api);
  const file = path.join(__dirname, "Board.figma.json");
  if (process.argv.includes("--fixture")) fs.writeFileSync(file, JSON.stringify(result, null, 2) + "\n", { flag: "wx" });
  assert.deepEqual(JSON.parse(JSON.stringify(result)), JSON.parse(fs.readFileSync(file, "utf8")));
  assert.equal(result.images["1:3"], png);
  assert.equal(result.frames[0].children[2].children[0].destination, "1:4/3:2");
  assert.equal(result.frames[0].children[0].colorVariable.name, "Ink");
  assert.equal(result.warnings.length, 0);
  await assert.rejects(exportSelection({ currentPage: { selection: [] } }), /Select/);
  console.log("Figma adapter and fixture OK");
})().catch(e => { console.error(e); process.exitCode = 1; });
