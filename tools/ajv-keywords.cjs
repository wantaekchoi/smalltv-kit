// ajv-cli -c: our schema's own annotation keywords. They validate nothing; strict mode only needs to know them.
// "inherits": where a left-out key comes from ("face", "system", "face, system"); "slots": a layout's slot boxes
// (docs/adr/0008, tools/features.py). A new annotation keyword goes here too, or `make schemacheck` (and CI) fails.
module.exports = (ajv) => {
  ajv.addKeyword({ keyword: "inherits", schemaType: "string" });
  ajv.addKeyword({ keyword: "slots", schemaType: "object" });
};
