plugins {
    alias(libs.plugins.kotlin.multiplatform)
}

kotlin {
    jvmToolchain(17)
    jvm()
    // androidTarget() comes with the Android app (design D1, D18).

    sourceSets {
        jvmMain.dependencies {
            // TLS 1.2 ECDHE-PSK and X25519 (the JDK has no PSK suites); pinned in the version catalog.
            implementation(libs.bouncycastle.prov)
            implementation(libs.bouncycastle.tls)
        }
        jvmTest.dependencies {
            implementation(kotlin("test"))
            implementation(libs.kotlinx.serialization.json)
        }
    }
}

tasks.withType<Test>().configureEach {
    // Tests read the shared fixtures in place (design D1).
    val fixtures = rootProject.projectDir.resolve("../test/pim_fixtures")
    systemProperty("pimFixtures", fixtures.canonicalPath)
    inputs.dir(fixtures).withPropertyName("pimFixtures").withPathSensitivity(PathSensitivity.RELATIVE)
    testLogging {
        events("failed")
        exceptionFormat = org.gradle.api.tasks.testing.logging.TestExceptionFormat.FULL
    }
}
