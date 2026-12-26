// Figma development plugin. No library, token, network call or document mutation.
"use strict";

async function exportSelection(figma) {
  const selection = figma.currentPage.selection;
  if (!selection.length) throw Error("Select a frame, component or set of screens first.");
  const document = { format: "DreamGUI.Figma/1", frames: [], images: {}, warnings: [] };
  let count = 0;
  const warn = (node, message) => document.warnings.push(node.name + " (" + node.id + ") " + message);

  async function variable(node, alias) {
    if (!alias || !alias.id) return;
    try {
      const v = await figma.variables.getVariableByIdAsync(alias.id);
      if (v) return { id: v.id, name: v.name, value: v.resolveForConsumer(node).value };
    } catch (_) { /* Detached or inaccessible library. */ }
    warn(node, "uses a variable whose resolved paint or number will be used directly.");
  }

  async function styleName(node, key) {
    const id = node[key];
    if (!id || id === figma.mixed) return;
    try {
      const style = await figma.getStyleByIdAsync(id);
      if (style) return style.name;
    } catch (_) { /* The library may be private. */ }
    warn(node, "uses a missing style. Exported the computed value.");
  }

  async function read(node, prefix, parent, expand) {
    if (++count > 10000) throw Error("Select fewer frames. More than 10,000 nodes after variant expansion.");
    const n = { id: prefix + node.id, name: node.name, type: node.type };
    // Groups expose children in the coordinate system of the nearest frame.
    n.x = node.x - (parent && parent.type === "GROUP" ? parent.x : 0);
    n.y = node.y - (parent && parent.type === "GROUP" ? parent.y : 0);
    for (const k of ["width", "height", "visible", "opacity", "clipsContent", "constraints",
      "layoutMode", "layoutWrap", "layoutGrow", "layoutAlign", "layoutPositioning",
      "layoutSizingHorizontal", "layoutSizingVertical", "itemSpacing", "primaryAxisAlignItems",
      "counterAxisAlignItems", "paddingLeft", "paddingRight", "paddingTop", "paddingBottom",
      "cornerRadius", "topLeftRadius", "topRightRadius", "bottomLeftRadius", "bottomRightRadius",
      "strokeWeight", "characters", "fontSize", "fontName", "letterSpacing", "lineHeight",
      "textAlignHorizontal", "textAlignVertical", "textDecoration", "variantProperties"]) {
      if (k in node && node[k] !== figma.mixed) n[k] = node[k];
    }
    const reactions = node.reactions || [];
    for (const r of reactions) {
      const actions = r.actions || (r.action ? [r.action] : []);
      for (const a of actions) {
        if (a.type === "NODE" && a.destinationId && r.trigger && r.trigger.type === "ON_CLICK" &&
            (a.navigation === "NAVIGATE" || a.navigation === "CHANGE_TO") && !n.destination) {
          n.destination = (a.navigation === "CHANGE_TO" ? prefix : "") + a.destinationId;
        } else warn(node, "has an additional or unsupported prototype action.");
      }
    }

    if (node.type === "INSTANCE" && expand) {
      const main = await node.getMainComponentAsync();
      if (main) n.componentId = main.id;
      if (main && main.parent && main.parent.type === "COMPONENT_SET") {
        // The live variant carries the instance's text and paint overrides. Other states use the master's tree.
        n.type = "COMPONENT_SET";
        n.children = [];
        const scope = n.id + "/";
        const current = await read(node, scope, parent, false);
        current.id = scope + main.id;
        current.name = main.name;
        if (!current.destination) {
          const master = await read(main, scope, null, false);
          current.destination = master.destination;
        }
        n.children.push(current);
        for (const sibling of main.parent.children) {
          if (sibling.id !== main.id) n.children.push(await read(sibling, scope, null, false));
        }
        delete n.destination;
        return n;
      }
    }
    if (node.type === "COMPONENT_SET") {
      n.children = [];
      for (const child of node.children) n.children.push(await read(child, prefix, node, expand));
      return n;
    }
    const fills = Array.isArray(node.fills) ? node.fills.filter(p => p.visible !== false) : [];
    const strokes = Array.isArray(node.strokes) ? node.strokes.filter(p => p.visible !== false) : [];
    const leaf = !node.children || !node.children.length || node.type === "BOOLEAN_OPERATION";
    const unsupported = ["VECTOR", "STAR", "LINE", "BOOLEAN_OPERATION", "POLYGON"].includes(node.type) ||
      fills.length > 1 || fills.some(p => p.type === "IMAGE" || p.type === "VIDEO") ||
      node.rotation || (node.effects || []).some(e => e.visible !== false && e.type.includes("BLUR"));
    if (leaf && unsupported && node.type !== "TEXT") {
      const pixels = await node.exportAsync({ format: "PNG", useAbsoluteBounds: true });
      document.images[n.id] = figma.base64Encode(pixels);
      n.image = n.id;
      n.opacity = 1;
      if (node.absoluteBoundingBox && node.rotation) {
        const box = node.absoluteBoundingBox;
        const origin = parent && parent.absoluteBoundingBox;
        n.x = box.x - (origin ? origin.x : 0);
        n.y = box.y - (origin ? origin.y : 0);
        n.width = box.width;
        n.height = box.height;
      }
      return n;
    }
    if (unsupported) warn(node, "has a complex container or text appearance. Editable children and first paint retained.");
    if (node.type === "TEXT" && (!n.fontName || !n.fontSize || node.fills === figma.mixed)) {
      const range = node.getStyledTextSegments(["fontName", "fontSize", "fills"])[0];
      if (range) {
        n.fontName = range.fontName;
        n.fontSize = range.fontSize;
        if (!fills.length && range.fills.length) fills.push(range.fills[0]);
      }
      warn(node, "uses mixed text formatting. Applied the first run to the whole string.");
    }
    n.fill = fills[0];
    n.stroke = strokes[0];
    n.fillStyle = await styleName(node, "fillStyleId");
    n.textStyle = await styleName(node, "textStyleId");
    n.effects = (node.effects || []).filter(e => e.visible !== false);
    const bound = node.boundVariables || {};
    for (const key of ["fontSize", "itemSpacing", "characters", "opacity"]) {
      if (bound[key]) n[key + "Variable"] = await variable(node, bound[key]);
    }
    if (n.fill && n.fill.boundVariables) n.colorVariable = await variable(node, n.fill.boundVariables.color);
    if (node.children) {
      n.children = [];
      for (const child of node.children) n.children.push(await read(child, prefix, node, expand));
    }
    return n;
  }
  for (const node of selection) document.frames.push(await read(node, "", null, true));
  return document;
}

if (typeof figma !== "undefined") {
  figma.showUI(__html__, { themeColors: true, width: 360, height: 190 });
  exportSelection(figma).then(document => figma.ui.postMessage({
    status: document.frames.length + " selected · " + Object.keys(document.images).length + " images · " +
      document.warnings.length + " warnings. Review details in the import preview.",
    document
  })).catch(error => figma.ui.postMessage({ status: String(error) }));
} else if (typeof module !== "undefined") {
  module.exports = exportSelection;
}
