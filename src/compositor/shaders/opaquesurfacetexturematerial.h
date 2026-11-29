#ifndef OPAQUESURFACETEXTUREMATERIAL_H
#define OPAQUESURFACETEXTUREMATERIAL_H

#include <QPointer>
#include <QSGMaterial>
#include <QSGTextureProvider>


class OpaqueSurfaceTextureMaterial : public QSGMaterial
{
public:
    OpaqueSurfaceTextureMaterial();
    void setTexture(QSGTexture *texture) { m_texture = texture; }
    // With a provider, the texture is fetched at render time, so a texture replaced by the provider is never used.
    void setTextureProvider(QSGTextureProvider *provider) { m_provider = provider; }
    QSGTexture *texture() const { return m_provider ? m_provider->texture() : m_texture; }

    QSGMaterialType *type() const override;
    QSGMaterialShader *createShader(QSGRendererInterface::RenderMode renderMode) const override;

    int compare(const QSGMaterial *other) const override;

private:
    QSGTexture *m_texture = nullptr;
    QPointer<QSGTextureProvider> m_provider;
};

#endif // OPAQUESURFACETEXTUREMATERIAL_H
