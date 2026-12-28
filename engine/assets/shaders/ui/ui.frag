#version 330 core

precision mediump float;
uniform sampler2D Texture;

layout (std140) uniform PassBlock
{
   mat4 u_ProjMtx;
   ivec4 u_Params; // x = sdf
};

in vec2 Frag_UV;
in vec4 Frag_Color;

out vec4 Out_Color;

const float SDF_EDGE = 128.0 / 255.0;   // Must match FONT_SDF_ONEDGE in font_core.h



void main()
{
   vec4 texel = texture(Texture, Frag_UV.st);

   if (u_Params.x != 0)
   {
      // Derivatives keep the antialiased edge about one screen pixel wide at any text size
      float edgeWidth = max(length(vec2(dFdx(texel.a), dFdy(texel.a))) * 0.70710678, 0.0001);
      float coverage = smoothstep(SDF_EDGE - edgeWidth, SDF_EDGE + edgeWidth, texel.a);
      Out_Color = vec4(Frag_Color.rgb * texel.rgb, Frag_Color.a * coverage);
      return;
   }

   Out_Color = Frag_Color * texel;
}