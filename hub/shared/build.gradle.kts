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
    // Task 8.4: the C++ device for PimSyncE2eTest, built with
    // `cmake --build build/test --target PimSyncE2eDevice`; the test is skipped
    // without it unless PIM_SYNC_E2E_REQUIRED=1.
    val e2eDevice = System.getenv("PIM_SYNC_E2E_DEVICE")?.let { File(it) }
        ?: rootProject.projectDir.resolve("../build/test/pim_sync_e2e/PimSyncE2eDevice")
    systemProperty("pimSyncE2eDevice", e2eDevice.absolutePath)
    System.getenv("PIM_SYNC_E2E_REQUIRED")?.let { environment("PIM_SYNC_E2E_REQUIRED", it) }
    if (e2eDevice.isFile) inputs.file(e2eDevice).withPropertyName("pimSyncE2eDevice")
    testLogging {
        events("failed")
        exceptionFormat = org.gradle.api.tasks.testing.logging.TestExceptionFormat.FULL
    }
}

// Test only: the windowless hub of HeadlessHub.kt for the emulator sync check. It confirms
// every pairing code by itself, so it lives in the test source set, never in the app.
// ./gradlew :shared:headlessHub -PhubDir=<store folder>
tasks.register<JavaExec>("headlessHub") {
    group = "verification"
    description = "Runs a windowless hub that confirms every pairing (test only)."
    val test = kotlin.jvm().compilations.getByName("test")
    dependsOn(test.compileAllTaskName)
    classpath = files(test.output.allOutputs, test.runtimeDependencyFiles)
    mainClass.set("org.crosspda.hub.net.HeadlessHubKt")
    // IPv4 listeners, as the desktop app: WSL2 forwards those to Windows' localhost.
    jvmArgs("-Djava.net.preferIPv4Stack=true")
    args(providers.gradleProperty("hubDir").orElse(layout.buildDirectory.dir("headless-hub").map { it.asFile.path }).get())
}
