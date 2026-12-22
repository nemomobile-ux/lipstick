#ifndef ROUNDEDCLIPMATERIAL_H
#define ROUNDEDCLIPMATERIAL_H

#include <QPointer>
#include <QSGMaterial>
#include <QSGTexture>
#include <QSGTextureProvider>

class RoundedClipMaterial : public QSGMaterial
{
public:
    RoundedClipMaterial();

    void setTexture(QSGTexture *texture) { m_texture = texture; }
    void setTextureProvider(QSGTextureProvider *provider) { m_provider = provider; }
    QSGTexture *texture() const { return m_provider ? m_provider->texture() : m_texture; }

    void setRadius(float r) { m_radius = r; }
    float radius() const { return m_radius; }

    void setItemSize(const QSizeF &s) { m_itemSize = s; }
    QSizeF itemSize() const { return m_itemSize; }

    QSGMaterialType *type() const override;
    QSGMaterialShader *createShader(QSGRendererInterface::RenderMode renderMode) const override;
    int compare(const QSGMaterial *other) const override;

private:
    QSGTexture *m_texture = nullptr;
    QPointer<QSGTextureProvider> m_provider;
    float m_radius = 0.0f;
    QSizeF m_itemSize;
};

#endif
