#version 450
// HairHarpy Toon's screen outline: one triangle over the whole pane (the viewport and scissor keep it to the pane)
void main() {
  const vec2 p = vec2((gl_VertexIndex << 1) & 2, gl_VertexIndex & 2);
  gl_Position = vec4(p * 2.0 - 1.0, 0.0, 1.0);
}
