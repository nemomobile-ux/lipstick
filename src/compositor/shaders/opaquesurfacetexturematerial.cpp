#include "opaquesurfacetexturematerial.h"
#include "opaquesurfacetextureshader.h"
#include <qsgtexture.h>

OpaqueSurfaceTextureMaterial::OpaqueSurfaceTextureMaterial()
{
    // The surface itself is opaque, but the item can be faded by its opacity.
    setFlag(Blending);
}

QSGMaterialType *OpaqueSurfaceTextureMaterial::type() const
{
    static QSGMaterialType type;
    return &type;
}

QSGMaterialShader *OpaqueSurfaceTextureMaterial::createShader(QSGRendererInterface::RenderMode renderMode) const
{
    return new OpaqueSurfaceTextureShader;
}

int OpaqueSurfaceTextureMaterial::compare(const QSGMaterial *other) const
{
    const OpaqueSurfaceTextureMaterial * const surface = static_cast<const OpaqueSurfaceTextureMaterial *>(other);

    QSGTexture *texture = this->texture();
    QSGTexture *otherTexture = surface->texture();
    return (texture ? texture->comparisonKey() : 0) - (otherTexture ? otherTexture->comparisonKey() : 0);
}
